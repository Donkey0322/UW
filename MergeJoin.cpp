#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <new>
#include <string>

#include <MemHierarchy.h>
#include "MergeJoin.h"
#include "RunStore.h"

// Phase 5 is this iterator object and is not part of the working set.
// Phase 6 is the join's operator-new working set: adopted rows, the group
// buffer, a spill reader or writer, and an output row before it is returned.
extern "C" void (* cs764_alloc_phase_hook) (int);

// Reducer faults. 0 is the real INNER join. The observer ignores these.
// 1 drop the first pair, 2 emit it twice, 3 change its payload,
// 4 match a NULL key, 5 match on the first key only,
// 6 swap the first two pairs across groups.
extern "C" int cs764_join_fault = 0;
// 1: spill write throws. 2: spill read throws.
extern "C" int cs764_join_io_fault = 0;
// 1 fails the first group-buffer expansion. 2 fails the next one.
// Neither value is an operator-new serial.
extern "C" int cs764_join_grow_fail = 0;
// 1 fails a spill handoff before the new row is adopted.
// 2 fails a group switch before the lookahead slot adopts the row.
extern "C" int cs764_join_handoff_fail = 0;
extern "C" void (* cs764_before_join_dir_assign) () = NULL;
extern "C" void (* cs764_before_join_output) () = NULL;
// The allocation driver sets this. A null hook leaves ownership with the
// operator that allocated the block. Join calls it for a record it now holds.
extern "C" void (* cs764_transfer_owned) (void *) = NULL;

static void transferVisit (void * const pointer, void * const)
{
	if (cs764_transfer_owned != NULL)
		cs764_transfer_owned (pointer);
} // transferVisit

int MergeJoinIterator::_live = 0;

static char const * const kFit = "join working set does not fit in MEMORY_SIZE";

static uint64_t writerCost ()
{
	return (uint64_t) sizeof (RunWriter) + (uint64_t) HDD_PAGE_SIZE;
} // writerCost

static uint64_t readerCost ()
{
	return (uint64_t) sizeof (RunReader) + (uint64_t) HDD_PAGE_SIZE;
} // readerCost

static uint64_t recommendedStringHeap (size_t const n)
{
	size_t const minCap = 23;
	if (n < minCap)
		return 0;
	size_t guess = (n + 1 + 7) & ~(size_t) 7;
	guess -= 1;
	if (guess == minCap)
		guess += 1;
	return (uint64_t) guess + 1;
} // recommendedStringHeap

static uint64_t stringHeapBytes (std::string const & text)
{
	char const * const data = text.data ();
	char const * const object = reinterpret_cast <char const *> (& text);
	if (data >= object  &&  data < object + sizeof text)
		return 0;
	return (uint64_t) text.capacity () + 1;
} // stringHeapBytes

static void checkKeys (Plan const * const side, std::vector<int> const & keys)
{
	if (side == NULL)
		throw PlanError ("join input is missing");
	if (keys.empty ())
		throw PlanError ("join requires a key");
	int const columns = side->columnCount ();
	for (size_t i = 0;  i < keys.size ();  ++ i)
	{
		if (keys [i] < 0)
			throw PlanError ("invalid join key");
		if (columns >= 0  &&  keys [i] >= columns)
			throw PlanError ("invalid join key");
	}
} // checkKeys

void * MergeJoinIterator::operator new (size_t const bytes)
{
	if (cs764_alloc_phase_hook != NULL)
		cs764_alloc_phase_hook (5);
	try
	{
		void * const pointer = ::operator new (bytes);
		if (cs764_alloc_phase_hook != NULL)
			cs764_alloc_phase_hook (0);
		return pointer;
	}
	catch (...)
	{
		if (cs764_alloc_phase_hook != NULL)
			cs764_alloc_phase_hook (0);
		throw;
	}
} // MergeJoinIterator::operator new

void MergeJoinIterator::operator delete (void * const pointer) noexcept
{
	::operator delete (pointer);
} // MergeJoinIterator::operator delete

MergeJoinPlan::MergeJoinPlan (Plan * const left, Plan * const right,
		std::vector<int> const & leftKeys, std::vector<int> const & rightKeys,
		JoinType const type)
	: _left (left), _right (right), _leftKeys (leftKeys), _rightKeys (rightKeys),
	  _setOperation (false), _kind ((int) type)
{
	TRACE (false);
	bool const implemented = _kind == (int) INNER
			||  _kind == (int) LEFT_OUTER
			||  _kind == (int) RIGHT_OUTER
			||  _kind == (int) FULL_OUTER
			||  _kind == (int) LEFT_SEMI
			||  _kind == (int) RIGHT_SEMI
			||  _kind == (int) LEFT_ANTI
			||  _kind == (int) RIGHT_ANTI;
	if (implemented)
	{
		if (_leftKeys.size () != _rightKeys.size ())
			throw PlanError ("join key counts differ");
		checkKeys (_left, _leftKeys);
		checkKeys (_right, _rightKeys);
	}
} // MergeJoinPlan::MergeJoinPlan

MergeJoinPlan::MergeJoinPlan (Plan * const left, Plan * const right,
		SetType const type)
	: _left (left), _right (right), _leftKeys (), _rightKeys (),
	  _setOperation (true), _kind ((int) type)
{
	TRACE (false);
	// Members are raw pointers. A throw skips the destructor, so the plans
	// already taken over have to be deleted on this path.
	try
	{
		if (type != INTERSECT  &&  type != UNION  &&  type != DIFFERENCE)
			throw PlanError ("set operation is not implemented");
		if (left == NULL  ||  right == NULL)
			throw PlanError ("join input is missing");
		int const leftColumns = left->columnCount ();
		int const rightColumns = right->columnCount ();
		// Known widths are rejected now, including two empty tables.
		if (leftColumns >= 0  &&  rightColumns >= 0  &&  leftColumns != rightColumns)
			throw PlanError ("set schema widths differ");
	}
	catch (...)
	{
		delete _left;
		delete _right;
		throw;
	}
} // MergeJoinPlan::MergeJoinPlan

MergeJoinPlan::~MergeJoinPlan ()
{
	TRACE (false);
	delete _left;
	delete _right;
} // MergeJoinPlan::~MergeJoinPlan

int MergeJoinPlan::columnCount () const
{
	if (_left == NULL  ||  _right == NULL)
		return -1;
	// SetType and JoinType share numeric values. UNION is not LEFT_OUTER.
	if (_setOperation)
	{
		int const left = _left->columnCount ();
		int const right = _right->columnCount ();
		if (left >= 0  &&  right >= 0)
		{
			if (left != right)
				throw PlanError ("set schema widths differ");
			return left;
		}
		if (left >= 0)
			return left;
		if (right >= 0)
			return right;
		return -1;
	}
	if (_kind == (int) LEFT_SEMI  ||  _kind == (int) LEFT_ANTI)
		return _left->columnCount ();
	if (_kind == (int) RIGHT_SEMI  ||  _kind == (int) RIGHT_ANTI)
		return _right->columnCount ();
	int const left = _left->columnCount ();
	int const right = _right->columnCount ();
	if (left < 0  ||  right < 0)
		return -1;
	if (left > 0x7fffffff - right)
		throw PlanError ("join schema is too wide");
	return left + right;
} // MergeJoinPlan::columnCount

Iterator * MergeJoinPlan::init () const
{
	TRACE (false);
	if (_setOperation)
	{
		if (_kind != (int) INTERSECT  &&  _kind != (int) UNION
				&&  _kind != (int) DIFFERENCE)
			throw PlanError ("set operation is not implemented");
	}
	else if (_kind != (int) INNER
			&&  _kind != (int) LEFT_OUTER
			&&  _kind != (int) RIGHT_OUTER
			&&  _kind != (int) FULL_OUTER
			&&  _kind != (int) LEFT_SEMI
			&&  _kind != (int) RIGHT_SEMI
			&&  _kind != (int) LEFT_ANTI
			&&  _kind != (int) RIGHT_ANTI)
		throw PlanError ("join type is not implemented");

	// The constructor already rejected empty, mismatched, and out-of-range
	// keys when the schema is known, including an empty table. Unknown
	// schemas are checked when the first row arrives.
	Iterator * const left = _left->init ();
	Iterator * right = NULL;
	try
	{
		right = _right->init ();
	}
	catch (...)
	{
		delete left;
		throw;
	}
	try
	{
		return new MergeJoinIterator (this, left, right);
	}
	catch (...)
	{
		// Allocation failed before the iterator took ownership, or the
		// constructor threw before _ownChildren. The destructor does not
		// delete the children in that case.
		delete right;
		delete left;
		throw;
	}
} // MergeJoinPlan::init

MergeJoinIterator::MergeJoinIterator (MergeJoinPlan const * const plan,
		Iterator * const left, Iterator * const right)
	: _plan (plan), _left (left), _right (right),
	  _leftRow (NULL), _rightRow (NULL), _cursor (NULL),
	  _reader (NULL), _writer (NULL), _repeatOut (NULL),
	  _crossLeft (NULL), _crossRight (NULL),
	  _queuedCount (0), _queuedPos (0),
	  _spilling (false), _emitting (false),
	  _leftDone (false), _rightDone (false), _done (false), _failed (false),
	  _dropped (false), _duplicated (false), _mutated (false),
	  _skipGroup (false), _didSkip (false), 	  _loadDropped (false),
	  _preSkipped (false),
	  _unmatchDropped (false),
	  _unmatchDuped (false),
	  _leftAdvance (false), _rightAdvance (false),
	  _emitKeySet (false), _leftReads (0), _rightReads (0),
	  _setSealed (false), _setEmitted (false), _setDisordered (false),
	  _setBlindDrop (false),
	  _setPresence (0), _setWidth (-1), _setCmp (0),
	  _emitKey1 (0), _emitKey2 (0),
	  _leftColumns (plan->_left == NULL ? -1 : plan->_left->columnCount ()),
	  _rightColumns (plan->_right == NULL ? -1 : plan->_right->columnCount ()),
	  _spills (0), _index (0),
	  _accounted (0), _peak (0), _groupBytes (0), _dirBytes (0),
	  _writerBytes (0), _readerBytes (0), _outputNeed (0), _maxRight (0),
	  _tempReady (false), _ownChildren (false), _growAttempts (0)
{
	TRACE (false);
	_queued [0] = NULL;
	_queued [1] = NULL;
	_outputHold = NULL;
	_replayHold = NULL;
	_filePath [0] = '\0';
	_ownChildren = true;
	if (_plan->_setOperation)
		_setWidth = _plan->columnCount ();
	++ _live;
} // MergeJoinIterator::MergeJoinIterator

MergeJoinIterator::~MergeJoinIterator ()
{
	TRACE (false);
	dropRecord (_leftRow);
	dropRecord (_rightRow);
	dropRecord (_cursor);
	dropRecord (_repeatOut);
	dropRecord (_crossLeft);
	dropRecord (_crossRight);
	dropRecord (_queued [0]);
	dropRecord (_queued [1]);
	dropRecord (_outputHold);
	dropRecord (_replayHold);
	for (size_t i = 0;  i < _group.size ();  ++ i)
		dropRecord (_group [i]);
	_group.clear ();
	if (_groupBytes != 0)
		release (_groupBytes);
	if (_reader != NULL)
	{
		if (_readerBytes != 0)
			release (_readerBytes);
		delete _reader;
	}
	if (_writer != NULL)
	{
		if (_writerBytes != 0)
			release (_writerBytes);
		delete _writer;
	}
	removeTemp ();
	releaseFolds (_obsLeft);
	releaseFolds (_obsRight);
	if (_ownChildren)
	{
		delete _left;
		delete _right;
	}
	-- _live;
} // MergeJoinIterator::~MergeJoinIterator

int MergeJoinIterator::joinLeftColumns () const
{
	return _leftColumns;
} // MergeJoinIterator::joinLeftColumns

int MergeJoinIterator::joinOutputSide () const
{
	if (_plan->_setOperation)
		return 0;
	if (_plan->_kind == (int) LEFT_SEMI  ||  _plan->_kind == (int) LEFT_ANTI)
		return 1;
	if (_plan->_kind == (int) RIGHT_SEMI  ||  _plan->_kind == (int) RIGHT_ANTI)
		return 2;
	return 0;
} // MergeJoinIterator::joinOutputSide

bool MergeJoinIterator::joinChecksSet () const
{
	return _plan->_setOperation;
} // MergeJoinIterator::joinChecksSet

WitnessRun const * MergeJoinIterator::expectedPairs () const
{
	return & _expected;
} // MergeJoinIterator::expectedPairs

bool MergeJoinIterator::room (uint64_t const extra) const
{
	if (extra == 0)
		return true;
	return extra <= (uint64_t) MEMORY_SIZE
			&&  _accounted <= (uint64_t) MEMORY_SIZE - extra;
} // MergeJoinIterator::room

void MergeJoinIterator::charge (uint64_t const bytes)
{
	if (bytes == 0)
		return;
	if ( ! room (bytes))
		throw PlanError (kFit);
	_accounted += bytes;
	if (_accounted > _peak)
		_peak = _accounted;
} // MergeJoinIterator::charge

void MergeJoinIterator::release (uint64_t const bytes)
{
	if (bytes == 0)
		return;
	if (bytes > _accounted)
		throw PlanError ("accounted memory was released past zero");
	_accounted -= bytes;
} // MergeJoinIterator::release

void MergeJoinIterator::dropRecord (Record * const row)
{
	if (row == NULL)
		return;
	release ((uint64_t) row->accountedBytes ());
	delete row;
} // MergeJoinIterator::dropRecord

void MergeJoinIterator::mark () const
{
	if (cs764_alloc_phase_hook != NULL)
		cs764_alloc_phase_hook (6);
} // MergeJoinIterator::mark

Record * MergeJoinIterator::readSide (Iterator * const input,
		std::vector<int> const & keys, Record const * const previous)
{
	// Phase 7 is scratch inside the child. A scan line freed before next()
	// returns is not adopted. The record that comes back is transferred below.
	if (cs764_alloc_phase_hook != NULL)
		cs764_alloc_phase_hook (7);
	Record * row = input->next ();
	mark ();
	if (row != NULL)
		row->visitAllocations (transferVisit, NULL);
	if (row == NULL)
	{
		// EOF is part of the input summary. The previous row is still owned
		// by the caller, so the key that just ended can be sealed here.
		// A set observer closes its own group here, before the reducer drops.
		if (_plan->_setOperation)
			observeSet (input == _left, previous, NULL);
		else
			endSide (input == _left, previous);
		return NULL;
	}
	try
	{
		charge ((uint64_t) row->accountedBytes ());
	}
	catch (...)
	{
		delete row;
		throw;
	}
	try
	{
		if ( ! row->isTsv ())
			throw PlanError ("MergeJoin supports TSV records only");
		for (size_t i = 0;  i < keys.size ();  ++ i)
		{
			if (keys [i] < 0  ||  keys [i] >= row->columns ())
				throw PlanError ("invalid join key");
		}
		if (_plan->_setOperation)
		{
			if (_setWidth < 0)
				_setWidth = row->columns ();
			else if (row->columns () != _setWidth)
				throw PlanError ("set schema widths differ");
		}
		if (previous != NULL  &&  previous->compareKeys (* row, & keys, NULL) > 0)
			throw PlanError (_plan->_setOperation
					? "set input is not sorted" : "join input is not sorted");
	}
	catch (...)
	{
		dropRecord (row);
		throw;
	}
	// Every accepted input row is observed before the caller matches, skips,
	// or loads a group. The set observer does not use the reducer's seal.
	if (_plan->_setOperation)
	{
		// The row is charged and not yet returned. A throw from the observer
		// has to drop it here; the caller does not own it yet.
		struct ChargedRow
		{
			MergeJoinIterator * owner;
			Record * row;
			~ChargedRow ()
			{
				if (row != NULL)
					owner->dropRecord (row);
			}
			Record * release ()
			{
				Record * const held = row;
				row = NULL;
				return held;
			}
		} charged = { this, row };
		observeSet (input == _left, previous, charged.row);
		row = charged.release ();
	}
	else
	{
		if (input == _left)
		{
			if (_leftColumns < 0)
				_leftColumns = row->columns ();
		}
		else if (_rightColumns < 0)
			_rightColumns = row->columns ();
		observeIncoming (input == _left, * row, previous);
	}
	if (input == _left)
		++ _leftReads;
	else
		++ _rightReads;
	return row;
} // MergeJoinIterator::readSide

int MergeJoinIterator::compareJoin (Record const & left, Record const & right,
		bool const firstOnly) const
{
	int const count = firstOnly ? 1 : (int) _plan->_leftKeys.size ();
	for (int i = 0;  i < count;  ++ i)
	{
		int const cmp = left.compareColumn (_plan->_leftKeys [(size_t) i],
				right, _plan->_rightKeys [(size_t) i]);
		if (cmp != 0)
			return cmp;
	}
	return 0;
} // MergeJoinIterator::compareJoin

int MergeJoinIterator::compareSame (Record const & left, Record const & right,
		std::vector<int> const & keys, bool const firstOnly) const
{
	int const count = firstOnly ? 1 : (int) keys.size ();
	for (int i = 0;  i < count;  ++ i)
	{
		int const column = keys [(size_t) i];
		int const cmp = left.compareColumn (column, right, column);
		if (cmp != 0)
			return cmp;
	}
	return 0;
} // MergeJoinIterator::compareSame

bool MergeJoinIterator::keyNull (Record const & row, std::vector<int> const & keys) const
{
	for (size_t i = 0;  i < keys.size ();  ++ i)
	{
		int const column = keys [i];
		if (column < 0  ||  column >= row.columns ())
			throw PlanError ("invalid join key");
		if (row.tsvFields () [(size_t) column].null)
			return true;
	}
	return false;
} // MergeJoinIterator::keyNull

bool MergeJoinIterator::reducerMatch (Record const & left, Record const & right) const
{
	bool const firstOnly = cs764_join_fault == 5;
	if (compareJoin (left, right, firstOnly) != 0)
		return false;
	if (cs764_join_fault == 4)
		return true;
	if (keyNull (left, _plan->_leftKeys)  ||  keyNull (right, _plan->_rightKeys))
		return false;
	return true;
} // MergeJoinIterator::reducerMatch

static void mixHash (uint64_t & hash, unsigned char const byte)
{
	hash ^= (uint64_t) byte;
	hash *= 0x100000001b3ULL;
} // mixHash

void MergeJoinIterator::hashKeys (Record const & row, std::vector<int> const & keys,
		uint64_t & hash1, uint64_t & hash2) const
{
	hash1 = 14695981039346656037ULL;
	hash2 = 0x84222325cbf29ce4ULL;
	for (size_t i = 0;  i < keys.size ();  ++ i)
	{
		int const column = keys [i];
		mixHash (hash1, (unsigned char) (i & 0xff));
		mixHash (hash2, (unsigned char) (i & 0xff));
		if (column < 0  ||  column >= row.columns ()
				||  row.tsvFields () [(size_t) column].null)
		{
			mixHash (hash1, 'N');
			mixHash (hash2, 'N');
			continue;
		}
		std::string const & text = row.tsvFields () [(size_t) column].text;
		mixHash (hash1, 'T');
		mixHash (hash2, 'T');
		size_t const length = text.size ();
		for (int shift = 56;  shift >= 0;  shift -= 8)
		{
			mixHash (hash1, (unsigned char) ((length >> shift) & 0xff));
			mixHash (hash2, (unsigned char) ((length >> shift) & 0xff));
		}
		for (size_t b = 0;  b < length;  ++ b)
		{
			mixHash (hash1, (unsigned char) text [b]);
			mixHash (hash2, (unsigned char) text [b]);
		}
	}
} // MergeJoinIterator::hashKeys

MergeJoinIterator::KeyFold MergeJoinIterator::foldRow (Record const & row,
		std::vector<int> const & keys, bool const isLeft) const
{
	KeyFold fold;
	hashKeys (row, keys, fold.key1, fold.key2);
	// Same side tag the output witness mixes into this half of a result.
	// fingerprint() stays untagged for sort, DISTINCT, and COUNT.
	row.fingerprintRange (0, row.columns (), fold.sum1, fold.sum2,
			isLeft ? 'L' : 'R');
	fold.count = 1;
	fold.nullKey = keyNull (row, keys);
	return fold;
} // MergeJoinIterator::foldRow

void MergeJoinIterator::releaseFolds (SideObs & side)
{
	std::vector<KeyFold> empty;
	side.extra.swap (empty);
	side.pos = 0;
	if (side.bytes == 0)
		return;
	uint64_t const bytes = side.bytes;
	side.bytes = 0;
	release (bytes);
} // MergeJoinIterator::releaseFolds

void MergeJoinIterator::parkFold (SideObs & side, KeyFold const & fold)
{
	if ( ! side.heldOpen)
	{
		side.held = fold;
		side.heldOpen = true;
		return;
	}
	// A second finished key is waiting on this side. Charge the buffer
	// before the push, including the old and new blocks while it grows.
	if (side.extra.size () == side.extra.capacity ())
	{
		size_t const oldCap = side.extra.capacity ();
		size_t const newCap = oldCap == 0 ? 1 : oldCap * 2;
		uint64_t const newBytes = (uint64_t) newCap * (uint64_t) sizeof (KeyFold);
		uint64_t const oldBytes = side.bytes;
		charge (newBytes);
		try
		{
			mark ();
			side.extra.reserve (newCap);
		}
		catch (...)
		{
			release (newBytes);
			throw;
		}
		if (oldBytes != 0)
			release (oldBytes);
		side.bytes = newBytes;
	}
	side.extra.push_back (side.held);
	side.held = fold;
} // MergeJoinIterator::parkFold

bool MergeJoinIterator::popFinished (SideObs & side, KeyFold & out)
{
	if (side.pos < side.extra.size ())
	{
		out = side.extra [side.pos];
		++ side.pos;
		if (side.pos == side.extra.size ())
			releaseFolds (side);
		return true;
	}
	if ( ! side.heldOpen)
		return false;
	out = side.held;
	side.heldOpen = false;
	return true;
} // MergeJoinIterator::popFinished

bool MergeJoinIterator::takeMatch (SideObs & side, KeyFold const & want, KeyFold & found)
{
	for (size_t i = side.pos;  i < side.extra.size ();  ++ i)
	{
		if (side.extra [i].key1 != want.key1  ||  side.extra [i].key2 != want.key2)
			continue;
		found = side.extra [i];
		side.extra [i] = side.extra [side.pos];
		++ side.pos;
		if (side.pos == side.extra.size ())
			releaseFolds (side);
		return true;
	}
	if ( ! side.heldOpen)
		return false;
	if (side.held.key1 != want.key1  ||  side.held.key2 != want.key2)
		return false;
	found = side.held;
	side.heldOpen = false;
	return true;
} // MergeJoinIterator::takeMatch

void MergeJoinIterator::flushFinished ()
{
	KeyFold left;
	while (popFinished (_obsLeft, left))
	{
		if (left.nullKey)
		{
			if (keepUnmatchedLeft ())
				contributeUnmatched (true, left);
			continue;
		}
		KeyFold right;
		if (takeMatch (_obsRight, left, right))
			contribute (left, right);
		else if (keepUnmatchedLeft ())
			contributeUnmatched (true, left);
	}
	KeyFold right;
	while (popFinished (_obsRight, right))
	{
		if (right.nullKey)
		{
			if (keepUnmatchedRight ())
				contributeUnmatched (false, right);
			continue;
		}
		if (keepUnmatchedRight ())
			contributeUnmatched (false, right);
	}
} // MergeJoinIterator::flushFinished

void MergeJoinIterator::closeKey (bool const isLeft, KeyFold done,
		Record const * const finishedRow)
{
	SideObs & self = isLeft ? _obsLeft : _obsRight;
	SideObs & other = isLeft ? _obsRight : _obsLeft;
	// A NULL key matches nothing, including the same NULL key on the other
	// side. Seal it as unmatched instead of pairing the two groups.
	if (done.nullKey)
	{
		bool const keep = isLeft ? keepUnmatchedLeft () : keepUnmatchedRight ();
		if (keep)
			contributeUnmatched (isLeft, done);
		return;
	}
	KeyFold match;
	if (takeMatch (other, done, match))
	{
		if (isLeft)
			contribute (done, match);
		else
			contribute (match, done);
		return;
	}
	bool const otherSame = other.curOpen
			&&  other.cur.key1 == done.key1  &&  other.cur.key2 == done.key2;
	Record const * const otherRow = isLeft ? _rightRow : _leftRow;
	bool otherBehind = false;
	if ( ! other.ended  &&  other.curOpen  &&  finishedRow != NULL  &&  otherRow != NULL)
	{
		Record const * const leftRow = isLeft ? finishedRow : otherRow;
		Record const * const rightRow = isLeft ? otherRow : finishedRow;
		int const cmp = compareJoin (* leftRow, * rightRow, false);
		// The other side still has a smaller key, so it may still reach this one.
		otherBehind = isLeft ? cmp > 0 : cmp < 0;
	}
	if ( ! other.ended  &&  (otherSame  ||  otherBehind))
	{
		parkFold (self, done);
		return;
	}
	// The other side is already past this key, or it has ended.
	bool const keep = isLeft ? keepUnmatchedLeft () : keepUnmatchedRight ();
	if (keep)
		contributeUnmatched (isLeft, done);
} // MergeJoinIterator::closeKey

void MergeJoinIterator::observeIncoming (bool const isLeft, Record const & row,
		Record const * const previous)
{
	SideObs & self = isLeft ? _obsLeft : _obsRight;
	std::vector<int> const & keys = isLeft ? _plan->_leftKeys : _plan->_rightKeys;
	KeyFold const one = foldRow (row, keys, isLeft);
	if ( ! self.curOpen)
	{
		self.cur = one;
		self.curOpen = true;
		return;
	}
	if (self.cur.key1 == one.key1  &&  self.cur.key2 == one.key2)
	{
		self.cur.sum1 += one.sum1;
		self.cur.sum2 += one.sum2;
		++ self.cur.count;
		if (one.nullKey)
			self.cur.nullKey = true;
		return;
	}
	KeyFold const done = self.cur;
	self.cur = one;
	closeKey (isLeft, done, previous);
} // MergeJoinIterator::observeIncoming

void MergeJoinIterator::endSide (bool const isLeft, Record const * const previous)
{
	SideObs & self = isLeft ? _obsLeft : _obsRight;
	if (self.ended)
		return;
	self.ended = true;
	if (self.curOpen)
	{
		KeyFold const done = self.cur;
		self.curOpen = false;
		closeKey (isLeft, done, previous);
	}
	if (_obsLeft.ended  &&  _obsRight.ended)
		flushFinished ();
} // MergeJoinIterator::endSide

void MergeJoinIterator::contribute (KeyFold const & left, KeyFold const & right)
{
	if (left.nullKey  ||  right.nullKey)
		return;
	if (left.key1 != right.key1  ||  left.key2 != right.key2)
		return;
	if (left.count == 0  ||  right.count == 0)
		return;
	// Existence joins emit each preserved row once. They do not form m * n.
	if (isExistence ())
	{
		if (_plan->_kind == (int) LEFT_SEMI)
			addPreserved (left);
		else if (_plan->_kind == (int) RIGHT_SEMI)
			addPreserved (right);
		return;
	}
	if (right.count != 0  &&  left.count > ~(uint64_t) 0 / right.count)
		throw PlanError ("join pair count overflow");
	uint64_t const pairs = left.count * right.count;
	if (_expected.count > ~(uint64_t) 0 - pairs)
		throw PlanError ("join pair count overflow");
	// Modular product of the two group sums. It equals the sum of the
	// per-pair products when every pair of this full key is emitted.
	_expected.sum1 += left.sum1 * right.sum1;
	_expected.sum2 += left.sum2 * right.sum2;
	_expected.count += pairs;
} // MergeJoinIterator::contribute

void MergeJoinIterator::contributeUnmatched (bool const isLeft, KeyFold const & fold)
{
	if (fold.count == 0)
		return;
	if (isExistence ())
	{
		bool const keep = isLeft
				? _plan->_kind == (int) LEFT_ANTI
				: _plan->_kind == (int) RIGHT_ANTI;
		if (keep)
			addPreserved (fold);
		return;
	}
	int const padColumns = isLeft ? _rightColumns : _leftColumns;
	if (padColumns < 0)
		throw PlanError ("join schema is unknown");
	uint64_t pad1 = 0;
	uint64_t pad2 = 0;
	// The pad stands in for the other side, so it uses that side's tag.
	Record::fingerprintNulls (padColumns, pad1, pad2, isLeft ? 'R' : 'L');
	if (_expected.count > ~(uint64_t) 0 - fold.count)
		throw PlanError ("join pair count overflow");
	if (isLeft)
	{
		_expected.sum1 += fold.sum1 * pad1;
		_expected.sum2 += fold.sum2 * pad2;
	}
	else
	{
		_expected.sum1 += pad1 * fold.sum1;
		_expected.sum2 += pad2 * fold.sum2;
	}
	_expected.count += fold.count;
} // MergeJoinIterator::contributeUnmatched

uint64_t MergeJoinIterator::outputBytesFor (Record const & left, Record const & right) const
{
	uint64_t const field = (uint64_t) sizeof (TsvField);
	uint64_t const cols = (uint64_t) left.columns () + (uint64_t) right.columns ();
	if (cols > ~(uint64_t) 0 / field)
		return ~(uint64_t) 0;
	uint64_t bytes = (uint64_t) sizeof (Record) + cols * field;
	for (int i = 0;  i < left.columns ();  ++ i)
	{
		uint64_t const heap = left.columnHeap (i);
		if (heap > ~(uint64_t) 0 - bytes)
			return ~(uint64_t) 0;
		bytes += heap;
	}
	for (int i = 0;  i < right.columns ();  ++ i)
	{
		uint64_t const heap = right.columnHeap (i);
		if (heap > ~(uint64_t) 0 - bytes)
			return ~(uint64_t) 0;
		bytes += heap;
	}
	return bytes;
} // MergeJoinIterator::outputBytesFor

uint64_t MergeJoinIterator::outputBytes (Record const & right) const
{
	if (_leftRow == NULL)
		return 0;
	return outputBytesFor (* _leftRow, right);
} // MergeJoinIterator::outputBytes

uint64_t MergeJoinIterator::outputUpper (uint64_t const rightAccounted) const
{
	if (_leftRow == NULL)
		return 0;
	uint64_t const field = (uint64_t) sizeof (TsvField);
	uint64_t bytes = (uint64_t) sizeof (Record);
	uint64_t const leftCols = (uint64_t) _leftRow->columns ();
	if (leftCols > ~(uint64_t) 0 / field)
		return ~(uint64_t) 0;
	bytes += leftCols * field;
	for (int i = 0;  i < _leftRow->columns ();  ++ i)
	{
		uint64_t const heap = _leftRow->columnHeap (i);
		if (heap > ~(uint64_t) 0 - bytes)
			return ~(uint64_t) 0;
		bytes += heap;
	}
	// The right record object is not copied. Its field buffer and string
	// heaps are. Subtracting one Record is the tight bound when the field
	// vector was reserved to the column count.
	uint64_t const record = (uint64_t) sizeof (Record);
	uint64_t const copied = rightAccounted > record ? rightAccounted - record : rightAccounted;
	if (copied > ~(uint64_t) 0 - bytes)
		return ~(uint64_t) 0;
	return bytes + copied;
} // MergeJoinIterator::outputUpper

uint64_t MergeJoinIterator::outputFromAccounted (uint64_t const leftAccounted,
		uint64_t const rightAccounted) const
{
	uint64_t const record = (uint64_t) sizeof (Record);
	uint64_t const copied = rightAccounted > record ? rightAccounted - record : rightAccounted;
	if (leftAccounted > ~(uint64_t) 0 - copied)
		return ~(uint64_t) 0;
	return leftAccounted + copied;
} // MergeJoinIterator::outputFromAccounted

void MergeJoinIterator::refreshOutputNeed ()
{
	_outputNeed = 0;
	if (_leftRow == NULL)
		return;
	bool any = false;
	for (size_t i = 0;  i < _group.size ();  ++ i)
	{
		if (_group [i] == NULL)
			continue;
		noteOutput (* _group [i]);
		any = true;
	}
	if (_cursor != NULL)
	{
		noteOutput (* _cursor);
		any = true;
	}
	if (any  ||  _maxRight == 0)
		return;
	uint64_t const est = outputFromAccounted ((uint64_t) _leftRow->accountedBytes (), _maxRight);
	if (est > _outputNeed)
		_outputNeed = est;
} // MergeJoinIterator::refreshOutputNeed

bool MergeJoinIterator::handoffFits (uint64_t const nextLeft, uint64_t const out) const
{
	if (out == ~(uint64_t) 0)
		return false;
	if ( ! room (nextLeft))
		return false;
	uint64_t const oldBytes = _leftRow == NULL ? 0 : (uint64_t) _leftRow->accountedBytes ();
	if (nextLeft > ~(uint64_t) 0 - out)
		return false;
	uint64_t const sum = nextLeft + out;
	if (sum <= oldBytes)
		return true;
	return room (sum - oldBytes);
} // MergeJoinIterator::handoffFits

void MergeJoinIterator::releaseReader ()
{
	if (_reader == NULL)
		return;
	if (_readerBytes != 0)
		release (_readerBytes);
	_readerBytes = 0;
	delete _reader;
	_reader = NULL;
} // MergeJoinIterator::releaseReader

InputPeek MergeJoinIterator::peekIncoming (Iterator * const input)
{
	// Phase 1 is the child's prefetch. It is not adopted into this join.
	if (cs764_alloc_phase_hook != NULL)
		cs764_alloc_phase_hook (1);
	InputPeek peek = input->peekNext (0);
	// NeedRoom means a row exists but room 0 could not size it. Ask again
	// with the free budget. Unknown cannot be resolved by offering room.
	if (peek.kind == InputPeekNeedRoom
			&&  _accounted < (uint64_t) MEMORY_SIZE)
	{
		uint64_t const free = (uint64_t) MEMORY_SIZE - _accounted;
		if (cs764_alloc_phase_hook != NULL)
			cs764_alloc_phase_hook (1);
		peek = input->peekNext (free);
	}
	mark ();
	return peek;
} // MergeJoinIterator::peekIncoming

void MergeJoinIterator::prepareUnknown (bool const releaseDoneReader,
		bool const finishSpill)
{
	// The next row's size is not known, so it cannot be proved to fit beside
	// the resident group. Free a finished replay reader first. Spill the
	// group only while the writer still fits, and do not reject the source:
	// the row may be small, and a pass-through also reports Unknown at EOF.
	// A row that truly does not fit is rejected when it is charged.
	if (releaseDoneReader)
		releaseReader ();
	if (_spilling  ||  _group.empty ())
		return;
	uint64_t const side = sideBytes ();
	if (side == ~(uint64_t) 0  ||  ! room (side))
		return;
	spillInMemory ();
	if (finishSpill)
		finishWriter ();
} // MergeJoinIterator::prepareUnknown

void MergeJoinIterator::prepareLeftHandoff ()
{
	if ( ! _emitting  ||  _leftRow == NULL  ||  _leftDone)
		return;
	InputPeek const peek = peekIncoming (_left);
	if (peek.kind == InputPeekEof)
		return;
	if (peek.kind != InputPeekKnown)
	{
		// Replay of this left row is finished. Drop its reader and the
		// resident group before the next left row is charged.
		prepareUnknown (true, true);
		return;
	}
	uint64_t const out = outputFromAccounted (peek.bytes, _maxRight);
	if (handoffFits (peek.bytes, out))
		return;
	// The replay reader is finished for this left row. Drop it before the
	// next left is charged, then open a new one in rewindGroup.
	if (_reader != NULL)
	{
		releaseReader ();
		if (handoffFits (peek.bytes, out))
			return;
	}
	if (_spilling  ||  _group.empty ())
		return;
	if ( ! room (sideBytes ()))
		return;
	spillInMemory ();
	finishWriter ();
} // MergeJoinIterator::prepareLeftHandoff

void MergeJoinIterator::noteOutput (Record const & right)
{
	uint64_t const bytes = outputBytes (right);
	if (bytes > _outputNeed)
		_outputNeed = bytes;
	uint64_t const row = (uint64_t) right.accountedBytes ();
	if (row > _maxRight)
		_maxRight = row;
} // MergeJoinIterator::noteOutput

uint64_t MergeJoinIterator::directoryReserve () const
{
	if (_tempReady)
		return 0;
	char tmpl [256];
	int const wrote = snprintf (tmpl, sizeof tmpl, "/tmp/cs764-join-%ld-XXXXXX",
			(long) getpid ());
	if (wrote <= 0  ||  (size_t) wrote >= sizeof tmpl)
		return ~(uint64_t) 0;
	std::string const empty;
	size_t const shortCap = empty.capacity ();
	size_t const length = (size_t) wrote;
	if (length <= shortCap)
		return 0;
	if (shortCap > (~(size_t) 0) / 2)
		return ~(uint64_t) 0;
	size_t const doubled = shortCap * 2;
	size_t const request = length > doubled ? length : doubled;
	return recommendedStringHeap (request);
} // MergeJoinIterator::directoryReserve

void MergeJoinIterator::ensureLeft ()
{
	if (_leftRow != NULL  ||  _leftDone)
		return;
	_leftRow = readSide (_left, _plan->_leftKeys, NULL);
	if (_leftRow == NULL)
		_leftDone = true;
	else if (_leftColumns < 0)
		_leftColumns = _leftRow->columns ();
} // MergeJoinIterator::ensureLeft

void MergeJoinIterator::ensureRight ()
{
	if (_rightRow != NULL  ||  _rightDone)
		return;
	_rightRow = readSide (_right, _plan->_rightKeys, NULL);
	if (_rightRow == NULL)
		_rightDone = true;
} // MergeJoinIterator::ensureRight

void MergeJoinIterator::dropLeft ()
{
	Record * const next = readSide (_left, _plan->_leftKeys, _leftRow);
	if (_plan->_setOperation)
		noteSetAdvance (true, _leftRow, next);
	dropRecord (_leftRow);
	_leftRow = next;
	if (_leftRow == NULL)
		_leftDone = true;
	else if (_leftColumns < 0)
		_leftColumns = _leftRow->columns ();
} // MergeJoinIterator::dropLeft

void MergeJoinIterator::dropRight ()
{
	Record * const next = readSide (_right, _plan->_rightKeys, _rightRow);
	if (_plan->_setOperation)
		noteSetAdvance (false, _rightRow, next);
	dropRecord (_rightRow);
	_rightRow = next;
	if (_rightRow == NULL)
		_rightDone = true;
} // MergeJoinIterator::dropRight

void MergeJoinIterator::drain ()
{
	ensureLeft ();
	ensureRight ();
	while (_leftRow != NULL)
		dropLeft ();
	while (_rightRow != NULL)
		dropRight ();
} // MergeJoinIterator::drain

uint64_t MergeJoinIterator::growthBytes () const
{
	if (_group.size () < _group.capacity ())
		return 0;
	size_t const cap = _group.capacity () == 0 ? 1 : _group.capacity () * 2;
	return (uint64_t) cap * (uint64_t) sizeof (Record *);
} // MergeJoinIterator::growthBytes

uint64_t MergeJoinIterator::sideBytes () const
{
	uint64_t const dir = directoryReserve ();
	if (dir == ~(uint64_t) 0)
		return ~(uint64_t) 0;
	uint64_t const writer = writerCost ();
	if (writer > ~(uint64_t) 0 - dir)
		return ~(uint64_t) 0;
	return writer + dir;
} // MergeJoinIterator::sideBytes

void MergeJoinIterator::growSlot ()
{
	if (_group.size () < _group.capacity ())
		return;
	size_t const oldCap = _group.capacity ();
	size_t const newCap = oldCap == 0 ? 1 : oldCap * 2;
	uint64_t const newBytes = (uint64_t) newCap * (uint64_t) sizeof (Record *);
	uint64_t const oldBytes = (uint64_t) oldCap * (uint64_t) sizeof (Record *);
	charge (newBytes);
	try
	{
		mark ();
		if (cs764_join_grow_fail != 0)
		{
			++ _growAttempts;
			if (_growAttempts == cs764_join_grow_fail)
				throw std::bad_alloc ();
		}
		_group.reserve (newCap);
	}
	catch (...)
	{
		release (newBytes);
		throw;
	}
	if (oldBytes != 0)
		release (oldBytes);
	_groupBytes = newBytes;
} // MergeJoinIterator::growSlot

void MergeJoinIterator::ensureTemp ()
{
	if (_tempReady)
		return;
	char tmpl [256];
	int const wrote = snprintf (tmpl, sizeof tmpl, "/tmp/cs764-join-%ld-XXXXXX",
			(long) getpid ());
	if (wrote < 0  ||  (size_t) wrote >= sizeof tmpl)
		throw PlanError ("cannot create join temporary directory");
	if (mkdtemp (tmpl) == NULL)
		throw PlanError ("cannot create join temporary directory");
	try
	{
		if (cs764_before_join_dir_assign != NULL)
			cs764_before_join_dir_assign ();
		mark ();
		_dir = tmpl;
	}
	catch (...)
	{
		rmdir (tmpl);
		throw;
	}
	try
	{
		charge (stringHeapBytes (_dir));
	}
	catch (...)
	{
		rmdir (tmpl);
		_dir.clear ();
		throw;
	}
	_dirBytes = stringHeapBytes (_dir);
	_tempReady = true;
} // MergeJoinIterator::ensureTemp

void MergeJoinIterator::removeTemp ()
{
	if ( ! _dir.empty ())
	{
		DIR * const dir = opendir (_dir.c_str ());
		if (dir != NULL)
		{
			while (dirent * ent = readdir (dir))
			{
				if (strcmp (ent->d_name, ".") == 0  ||  strcmp (ent->d_name, "..") == 0)
					continue;
				char path [512];
				snprintf (path, sizeof path, "%s/%s", _dir.c_str (), ent->d_name);
				unlink (path);
			}
			closedir (dir);
		}
		rmdir (_dir.c_str ());
		_dir.clear ();
	}
	if (_dirBytes != 0)
	{
		release (_dirBytes);
		_dirBytes = 0;
	}
	_tempReady = false;
	_filePath [0] = '\0';
} // MergeJoinIterator::removeTemp

void MergeJoinIterator::openWriter (Record const & sample)
{
	ensureTemp ();
	if (cs764_join_io_fault == 1)
		throw PlanError ("cannot write run");
	snprintf (_filePath, sizeof _filePath, "%s/group-%d.run", _dir.c_str (), _spills);
	charge (writerCost ());
	try
	{
		mark ();
		_writer = new RunWriter (_filePath, true, 0, (uint32_t) sample.columns ());
	}
	catch (...)
	{
		release (writerCost ());
		throw;
	}
	_writerBytes = writerCost ();
	++ _spills;
} // MergeJoinIterator::openWriter

void MergeJoinIterator::finishWriter ()
{
	if (_writer == NULL)
		return;
	_writer->finish ();
	release (_writerBytes);
	_writerBytes = 0;
	delete _writer;
	_writer = NULL;
	dropRecord (_cursor);
	_cursor = NULL;
} // MergeJoinIterator::finishWriter

// Success: _cursor owns row and the previous cursor is released.
// Failure: the caller still owns row. _cursor is unchanged, and this
// function does not delete row.
void MergeJoinIterator::writeKeep (Record * const row)
{
	if (cs764_join_io_fault == 1)
		throw PlanError ("cannot write run");
	_writer->write (* row);
	dropRecord (_cursor);
	_cursor = row;
} // MergeJoinIterator::writeKeep

void MergeJoinIterator::freeGroupBuffer ()
{
	uint64_t const bytes = _groupBytes;
	std::vector<Record *> empty;
	_group.swap (empty);
	if (bytes != 0)
		release (bytes);
	_groupBytes = 0;
} // MergeJoinIterator::freeGroupBuffer

void MergeJoinIterator::spillInMemory ()
{
	if (_spilling  ||  _group.empty ())
		return;
	openWriter (* _group [0]);
	for (size_t i = 0;  i < _group.size ();  ++ i)
	{
		if (cs764_join_io_fault == 1)
			throw PlanError ("cannot write run");
		_writer->write (* _group [i]);
		if (i + 1 == _group.size ())
		{
			// Still charged. The next order check needs this row, and the
			// file already has its bytes.
			_cursor = _group [i];
			_group [i] = NULL;
		}
		else
		{
			dropRecord (_group [i]);
			_group [i] = NULL;
		}
	}
	freeGroupBuffer ();
	_spilling = true;
} // MergeJoinIterator::spillInMemory

void MergeJoinIterator::prepareForRightRow ()
{
	if (_spilling  ||  _rightDone  ||  _group.empty ())
		return;
	// room 0 asks a TSV scan for the size without retaining the row.
	InputPeek const peek = peekIncoming (_right);
	if (peek.kind == InputPeekEof)
		return;
	if (peek.kind != InputPeekKnown)
	{
		// Spill before the row is charged. The writer stays open and the
		// cursor remains the order check for the next read.
		prepareUnknown (false, false);
		return;
	}
	uint64_t const growth = growthBytes ();
	if (peek.bytes > ~(uint64_t) 0 - growth)
		throw PlanError (kFit);
	uint64_t const need = peek.bytes + growth;
	uint64_t const out = outputUpper (peek.bytes);
	uint64_t const side = sideBytes ();
	// The peeked row is either the next group member or the lookahead. Either
	// way it is live together with the retained left row, the group, and one
	// full output row. Spill before reading it, while the writer still fits.
	bool const outFits = out != ~(uint64_t) 0
			&&  out <= ~(uint64_t) 0 - need  &&  room (need + out);
	bool const sideFits = side != ~(uint64_t) 0
			&&  side <= ~(uint64_t) 0 - need  &&  room (need + side);
	bool const fits = room (need)  &&  outFits  &&  sideFits;
	if (fits)
		return;
	if (side == ~(uint64_t) 0  ||  ! room (side))
		throw PlanError (kFit);
	spillInMemory ();
} // MergeJoinIterator::prepareForRightRow

// Success: the group or _cursor owns row.
// Failure: the caller still owns row. Paths that used to delete it here
// now leave that to the caller, so a catch cannot delete it a second time.
// The caller releases the ledger when it actually deletes the row.
void MergeJoinIterator::pushGroup (Record * const row)
{
	if (cs764_join_handoff_fail == 1  &&  ! _spilling  &&  ! _group.empty ())
	{
		// The retained group is spilled first. This row is the handoff and
		// is not adopted.
		spillInMemory ();
		if (_writer == NULL)
			openWriter (* row);
		_spilling = true;
		throw std::bad_alloc ();
	}
	if (_spilling)
	{
		if (_writer == NULL)
			openWriter (* row);
		writeKeep (row);
		return;
	}
	uint64_t const growth = growthBytes ();
	uint64_t const out = outputBytes (* row);
	uint64_t const side = sideBytes ();
	// The row is already charged. Keeping it must still leave room for one
	// output row on top of the retained inputs, and for a later spill.
	if (room (growth)  &&  out != ~(uint64_t) 0  &&  room (out)
			&&  side != ~(uint64_t) 0  &&  room (side))
	{
		growSlot ();
		_group.push_back (row);
		return;
	}
	if (side == ~(uint64_t) 0  ||  ! room (side))
		throw PlanError (kFit);
	spillInMemory ();
	if (_writer == NULL)
		openWriter (* row);
	_spilling = true;
	writeKeep (row);
} // MergeJoinIterator::pushGroup

void MergeJoinIterator::loadGroup ()
{
	// first leaves _rightRow before noteOutput and pushGroup. Each later row
	// is also local until pushGroup adopts it, the lookahead slot adopts it,
	// or fault 8 parks it in skipped. pushGroup and writeKeep do not delete
	// on failure, so only the owner that still holds the pointer deletes it.
	bool const firstOnly = cs764_join_fault == 5;
	Record * first = _rightRow;
	_rightRow = NULL;
	_outputNeed = 0;
	_maxRight = 0;
	try
	{
		noteOutput (* first);
		pushGroup (first);
		first = NULL;
	}
	catch (...)
	{
		dropRecord (first);
		throw;
	}
	Record * skipped = NULL;
	try
	{
		for (;;)
		{
			prepareForRightRow ();
			Record const * const previous = skipped != NULL
					? (Record const *) skipped
					: (_spilling
							? (Record const *) _cursor
							: (Record const *) _group.back ());
			Record * next = readSide (_right, _plan->_rightKeys, previous);
			if (next == NULL)
			{
				dropRecord (skipped);
				skipped = NULL;
				_rightDone = true;
				break;
			}
			try
			{
				int const cmp = compareSame (* previous, * next, _plan->_rightKeys, firstOnly);
				dropRecord (skipped);
				skipped = NULL;
				if (cmp != 0)
				{
					// Group switch. The row is not the lookahead until stored.
					if (cs764_join_handoff_fail == 2)
						throw std::bad_alloc ();
					_rightRow = next;
					next = NULL;
					break;
				}
				// The row was observed in readSide, before this load-drop fault.
				noteOutput (* next);
				bool const haveReducerRow = _spilling  ||  ! _group.empty ();
				if (cs764_join_fault == 8  &&  ! _loadDropped  &&  haveReducerRow)
				{
					_loadDropped = true;
					skipped = next;
					next = NULL;
					continue;
				}
				pushGroup (next);
				next = NULL;
			}
			catch (...)
			{
				dropRecord (next);
				throw;
			}
		}
	}
	catch (...)
	{
		dropRecord (skipped);
		throw;
	}
	if ( ! _spilling  &&  _rightRow != NULL  &&  ! _group.empty ())
	{
		uint64_t const out = outputBytes (* _group.back ());
		if (out == ~(uint64_t) 0  ||  ! room (out))
		{
			if ( ! room (sideBytes ()))
				throw PlanError (kFit);
			spillInMemory ();
		}
	}
	finishWriter ();
	rewindGroup ();
} // MergeJoinIterator::loadGroup

void MergeJoinIterator::rewindGroup ()
{
	_index = 0;
	if ( ! _spilling)
		return;
	if (_reader != NULL)
	{
		release (_readerBytes);
		_readerBytes = 0;
		delete _reader;
		_reader = NULL;
	}
	if (cs764_join_io_fault == 2)
		throw PlanError ("cannot read run");
	// Replay holds the reader, one source row, and the output row together
	// with the left row and any lookahead already charged.
	uint64_t replay = readerCost ();
	if (_maxRight > ~(uint64_t) 0 - replay  ||  _outputNeed > ~(uint64_t) 0 - replay - _maxRight)
		throw PlanError (kFit);
	replay += _maxRight + _outputNeed;
	if ( ! room (replay))
		throw PlanError (kFit);
	charge (readerCost ());
	try
	{
		mark ();
		_reader = new RunReader (_filePath);
	}
	catch (...)
	{
		release (readerCost ());
		throw;
	}
	_readerBytes = readerCost ();
} // MergeJoinIterator::rewindGroup

void MergeJoinIterator::closeGroup ()
{
	for (size_t i = 0;  i < _group.size ();  ++ i)
	{
		dropRecord (_group [i]);
		_group [i] = NULL;
	}
	{
		uint64_t const bytes = _groupBytes;
		std::vector<Record *> empty;
		_group.swap (empty);
		if (bytes != 0)
			release (bytes);
		_groupBytes = 0;
	}
	dropRecord (_cursor);
	_cursor = NULL;
	if (_reader != NULL)
	{
		release (_readerBytes);
		_readerBytes = 0;
		delete _reader;
		_reader = NULL;
	}
	if (_writer != NULL)
	{
		release (_writerBytes);
		_writerBytes = 0;
		delete _writer;
		_writer = NULL;
	}
	_spilling = false;
	_index = 0;
	dropRecord (_replayHold);
	_replayHold = NULL;
} // MergeJoinIterator::closeGroup

Record * MergeJoinIterator::concat (Record const & left, Record const & right,
		bool const mutate)
{
	if (cs764_before_join_output != NULL)
		cs764_before_join_output ();
	std::vector<TsvField> fields;
	fields.reserve (left.tsvFields ().size () + right.tsvFields ().size ());
	// Fault 13 reverses the output to right columns then left columns.
	bool const swap = cs764_join_fault == 13;
	Record const & first = swap ? right : left;
	Record const & second = swap ? left : right;
	for (size_t i = 0;  i < first.tsvFields ().size ();  ++ i)
		fields.push_back (first.tsvFields () [i]);
	for (size_t i = 0;  i < second.tsvFields ().size ();  ++ i)
		fields.push_back (second.tsvFields () [i]);
	if (mutate  &&  ! fields.empty ())
	{
		fields [0].null = false;
		fields [0].text = "MUTATED";
	}
	mark ();
	Record * const out = new Record (std::move (fields));
	try
	{
		charge ((uint64_t) out->accountedBytes ());
	}
	catch (...)
	{
		delete out;
		throw;
	}
	return out;
} // MergeJoinIterator::concat

Record * MergeJoinIterator::takeQueued ()
{
	if (_queuedPos >= _queuedCount)
		return NULL;
	Record * const row = _queued [_queuedPos];
	_queued [_queuedPos] = NULL;
	++ _queuedPos;
	release ((uint64_t) row->accountedBytes ());
	return row;
} // MergeJoinIterator::takeQueued

void MergeJoinIterator::holdCross (Record const & right)
{
	mark ();
	Record * const leftCopy = _leftRow->clone ();
	try
	{
		charge ((uint64_t) leftCopy->accountedBytes ());
	}
	catch (...)
	{
		delete leftCopy;
		throw;
	}
	mark ();
	Record * rightCopy = NULL;
	try
	{
		rightCopy = right.clone ();
		charge ((uint64_t) rightCopy->accountedBytes ());
	}
	catch (...)
	{
		dropRecord (leftCopy);
		delete rightCopy;
		throw;
	}
	_crossLeft = leftCopy;
	_crossRight = rightCopy;
} // MergeJoinIterator::holdCross

void MergeJoinIterator::queueCross (Record const & right)
{
	Record * const first = concat (* _crossLeft, right, false);
	Record * second = NULL;
	try
	{
		second = concat (* _leftRow, * _crossRight, false);
	}
	catch (...)
	{
		dropRecord (first);
		throw;
	}
	dropRecord (_crossLeft);
	dropRecord (_crossRight);
	_crossLeft = NULL;
	_crossRight = NULL;
	_queued [0] = first;
	_queued [1] = second;
	_queuedCount = 2;
	_queuedPos = 0;
} // MergeJoinIterator::queueCross

void MergeJoinIterator::flushCross ()
{
	if (_crossLeft == NULL)
		return;
	Record * const row = concat (* _crossLeft, * _crossRight, false);
	dropRecord (_crossLeft);
	dropRecord (_crossRight);
	_crossLeft = NULL;
	_crossRight = NULL;
	_queued [0] = row;
	_queuedCount = 1;
	_queuedPos = 0;
} // MergeJoinIterator::flushCross

Record * MergeJoinIterator::emitOne ()
{
	// Owns a spill-replay row from the moment it is charged. concat, clone,
	// and every other later step can throw; the destructor still drops it.
	struct ReplayOwner
	{
		MergeJoinIterator * self;
		Record * row;
		ReplayOwner () : self (NULL), row (NULL) {}
		~ReplayOwner ()
		{
			if (row != NULL  &&  self != NULL)
				self->dropRecord (row);
		}
		void arm (MergeJoinIterator * const owner, Record * const kept)
		{
			self = owner;
			row = kept;
		}
	};

	for (;;)
	{
		ReplayOwner owned;
		Record * right = NULL;
		if ( ! _spilling)
		{
			if (_index >= _group.size ())
				return NULL;
			right = _group [_index];
			++ _index;
		}
		else
		{
			if (_replayHold != NULL)
			{
				right = _replayHold;
				_replayHold = NULL;
				owned.arm (this, right);
			}
			else
			{
				mark ();
				right = _reader->next ();
				mark ();
				if (right == NULL)
					return NULL;
				try
				{
					charge ((uint64_t) right->accountedBytes ());
				}
				catch (...)
				{
					delete right;
					throw;
				}
				owned.arm (this, right);
			}
		}

		if ( ! reducerMatch (* _leftRow, * right))
			continue;
		if (cs764_join_fault == 1  &&  ! _dropped)
		{
			_dropped = true;
			continue;
		}
		if (cs764_join_fault == 6  &&  _crossLeft == NULL)
		{
			holdCross (* right);
			continue;
		}
		if (cs764_join_fault == 6)
		{
			queueCross (* right);
			return takeQueued ();
		}

		bool const mutate = cs764_join_fault == 3  &&  ! _mutated;
		Record * const out = concat (* _leftRow, * right, mutate);
		if (mutate)
			_mutated = true;
		if (cs764_join_fault == 2  &&  ! _duplicated)
		{
			_duplicated = true;
			try
			{
				mark ();
				_repeatOut = out->clone ();
				charge ((uint64_t) _repeatOut->accountedBytes ());
			}
			catch (...)
			{
				dropRecord (out);
				throw;
			}
		}
		release ((uint64_t) out->accountedBytes ());
		return out;
	}
} // MergeJoinIterator::emitOne

bool MergeJoinIterator::advanceLeft ()
{
	bool const firstOnly = cs764_join_fault == 5;
	prepareLeftHandoff ();
	Record * const next = readSide (_left, _plan->_leftKeys, _leftRow);
	if (next == NULL)
	{
		dropRecord (_leftRow);
		_leftRow = NULL;
		_leftDone = true;
		return false;
	}
	if (compareSame (* _leftRow, * next, _plan->_leftKeys, firstOnly) != 0)
	{
		dropRecord (_leftRow);
		_leftRow = next;
		return false;
	}
	// Same key. Old and new left rows overlap with the group, the reader,
	// and the lookahead. Spill before the old row is dropped if the output
	// built from the new left does not fit on that set.
	if ( ! _spilling  &&  ! _group.empty ())
	{
		uint64_t out = 0;
		bool saw = false;
		bool bad = false;
		for (size_t i = 0;  i < _group.size ();  ++ i)
		{
			if (_group [i] == NULL)
				continue;
			uint64_t const one = outputBytesFor (* next, * _group [i]);
			if (one == ~(uint64_t) 0)
			{
				bad = true;
				break;
			}
			if ( ! saw  ||  one > out)
				out = one;
			saw = true;
		}
		uint64_t const oldBytes = (uint64_t) _leftRow->accountedBytes ();
		bool const fits = saw  &&  ! bad
				&&  (out <= oldBytes  ||  room (out - oldBytes));
		if (saw  &&  ! fits)
		{
			if ( ! room (sideBytes ()))
			{
				dropRecord (next);
				throw PlanError (kFit);
			}
			spillInMemory ();
			finishWriter ();
		}
	}
	dropRecord (_leftRow);
	_leftRow = next;
	refreshOutputNeed ();
	try
	{
		rewindGroup ();
	}
	catch (...)
	{
		throw;
	}
	return true;
} // MergeJoinIterator::advanceLeft

bool MergeJoinIterator::keepUnmatchedLeft () const
{
	return _plan->_kind == (int) LEFT_OUTER  ||  _plan->_kind == (int) FULL_OUTER
			||  _plan->_kind == (int) LEFT_ANTI;
} // MergeJoinIterator::keepUnmatchedLeft

bool MergeJoinIterator::keepUnmatchedRight () const
{
	return _plan->_kind == (int) RIGHT_OUTER  ||  _plan->_kind == (int) FULL_OUTER
			||  _plan->_kind == (int) RIGHT_ANTI;
} // MergeJoinIterator::keepUnmatchedRight

uint64_t MergeJoinIterator::nullPadBytes (Record const & row, bool const rowIsLeft) const
{
	int const pad = rowIsLeft ? _rightColumns : _leftColumns;
	if (pad < 0)
		return ~(uint64_t) 0;
	uint64_t const field = (uint64_t) sizeof (TsvField);
	uint64_t const cols = (uint64_t) row.columns () + (uint64_t) pad;
	if (cols > ~(uint64_t) 0 / field)
		return ~(uint64_t) 0;
	uint64_t bytes = (uint64_t) sizeof (Record) + cols * field;
	for (int i = 0;  i < row.columns ();  ++ i)
	{
		uint64_t const heap = row.columnHeap (i);
		if (heap > ~(uint64_t) 0 - bytes)
			return ~(uint64_t) 0;
		bytes += heap;
	}
	return bytes;
} // MergeJoinIterator::nullPadBytes

Record * MergeJoinIterator::padOutput (Record const & row, bool const rowIsLeft)
{
	int const pad = rowIsLeft ? _rightColumns : _leftColumns;
	int const realColumns = rowIsLeft ? _leftColumns : _rightColumns;
	if (pad < 0  ||  realColumns < 0)
		throw PlanError ("join schema is unknown");
	uint64_t const bytes = nullPadBytes (row, rowIsLeft);
	if (bytes == ~(uint64_t) 0  ||  ! room (bytes))
		throw PlanError (kFit);
	if (cs764_before_join_output != NULL)
		cs764_before_join_output ();
	std::vector<TsvField> fields;
	fields.reserve ((size_t) row.columns () + (size_t) pad);
	bool const swap = cs764_join_fault == 13;
	bool const nullsFirst = swap ? rowIsLeft : ! rowIsLeft;
	if (nullsFirst)
	{
		for (int i = 0;  i < pad;  ++ i)
		{
			TsvField field;
			field.null = true;
			fields.push_back (field);
		}
	}
	for (size_t i = 0;  i < row.tsvFields ().size ();  ++ i)
		fields.push_back (row.tsvFields () [i]);
	if ( ! nullsFirst)
	{
		for (int i = 0;  i < pad;  ++ i)
		{
			TsvField field;
			field.null = true;
			fields.push_back (field);
		}
	}
	if (cs764_join_fault == 12)
	{
		for (size_t i = 0;  i < fields.size ();  ++ i)
		{
			if ( ! fields [i].null)
				continue;
			fields [i].null = false;
			fields [i].text.clear ();
			break;
		}
	}
	if (cs764_join_fault == 15  &&  ! fields.empty ())
		fields.pop_back ();
	mark ();
	Record * const out = new Record (std::move (fields));
	try
	{
		charge ((uint64_t) out->accountedBytes ());
	}
	catch (...)
	{
		delete out;
		throw;
	}
	return out;
} // MergeJoinIterator::padOutput

Record * MergeJoinIterator::takeUnmatched (bool const isLeft)
{
	Record * const slot = isLeft ? _leftRow : _rightRow;
	if (slot == NULL)
		return NULL;
	bool const otherDone = isLeft ? (_rightRow == NULL) : (_leftRow == NULL);
	bool const keep = isLeft ? keepUnmatchedLeft () : keepUnmatchedRight ();
	bool const dropTail = cs764_join_fault == 14  &&  otherDone;
	bool const dropOne = cs764_join_fault == 10  &&  ! _unmatchDropped;
	if ( ! keep  ||  dropTail  ||  dropOne)
	{
		if (dropOne)
			_unmatchDropped = true;
		if (isLeft)
			dropLeft ();
		else
			dropRight ();
		return NULL;
	}
	Record * const out = padOutput (* slot, isLeft);
	try
	{
		if (cs764_join_fault == 11  &&  ! _unmatchDuped)
		{
			_unmatchDuped = true;
			mark ();
			_repeatOut = out->clone ();
			try
			{
				charge ((uint64_t) _repeatOut->accountedBytes ());
			}
			catch (...)
			{
				delete _repeatOut;
				_repeatOut = NULL;
				throw;
			}
		}
		release ((uint64_t) out->accountedBytes ());
	}
	catch (...)
	{
		dropRecord (out);
		throw;
	}
	// Leave this input charged and unread-past. The following next() reads
	// the next row, while this row is still here for the order check and
	// the observer. Reading it now would also keep `out` and that next row.
	if (isLeft)
		_leftAdvance = true;
	else
		_rightAdvance = true;
	return out;
} // MergeJoinIterator::takeUnmatched

void MergeJoinIterator::advancePending ()
{
	if (_leftAdvance)
	{
		_leftAdvance = false;
		dropLeft ();
	}
	if (_rightAdvance)
	{
		_rightAdvance = false;
		dropRight ();
	}
} // MergeJoinIterator::advancePending

bool MergeJoinIterator::prime ()
{
	ensureLeft ();
	ensureRight ();
	if (_leftRow != NULL  &&  _rightRow != NULL)
		return true;
	drain ();
	return false;
} // MergeJoinIterator::prime

Record * MergeJoinIterator::pump ()
{
	for (;;)
	{
		Record * const queued = takeQueued ();
		if (queued != NULL)
			return queued;
		if (_repeatOut != NULL)
		{
			Record * const row = _repeatOut;
			_repeatOut = NULL;
			release ((uint64_t) row->accountedBytes ());
			return row;
		}
		if (_emitting)
		{
			if ( ! _skipGroup)
			{
				Record * const row = emitOne ();
				if (row != NULL)
					return row;
			}
			if (advanceLeft ())
				continue;
			closeGroup ();
			_skipGroup = false;
			_emitting = false;
			continue;
		}
		// The unmatched row returned by the previous next() is still in its
		// slot. Read past it now, after that output has been given back.
		advancePending ();
		ensureLeft ();
		ensureRight ();
		if (_leftRow != NULL  &&  _rightRow != NULL)
		{
			bool const firstOnly = cs764_join_fault == 5;
			int const cmp = compareJoin (* _leftRow, * _rightRow, firstOnly);
			bool const nullKey = keyNull (* _leftRow, _plan->_leftKeys)
					||  keyNull (* _rightRow, _plan->_rightKeys);
			// Equal NULL keys are not a match. Fault 4 forces the old
			// cartesian so the witness can see that mistake.
			if (cmp == 0  &&  ( ! nullKey  ||  cs764_join_fault == 4))
			{
				if (cs764_join_fault == 9  &&  ! _preSkipped)
				{
					_preSkipped = true;
					while (_leftRow != NULL
							&&  compareJoin (* _leftRow, * _rightRow, false) == 0)
						dropLeft ();
					continue;
				}
				loadGroup ();
				_emitting = true;
				if (cs764_join_fault == 7  &&  ! _didSkip)
				{
					_skipGroup = true;
					_didSkip = true;
				}
				continue;
			}
			if (cmp < 0  ||  cmp == 0)
			{
				Record * const row = takeUnmatched (true);
				if (row != NULL)
					return row;
				continue;
			}
			Record * const row = takeUnmatched (false);
			if (row != NULL)
				return row;
			continue;
		}
		if (_leftRow != NULL)
		{
			Record * const row = takeUnmatched (true);
			if (row != NULL)
				return row;
			continue;
		}
		if (_rightRow != NULL)
		{
			Record * const row = takeUnmatched (false);
			if (row != NULL)
				return row;
			continue;
		}
		flushCross ();
		Record * const held = takeQueued ();
		if (held != NULL)
			return held;
		if (_failed)
			return NULL;
		_expected.complete = true;
		_done = true;
		return NULL;
	}
} // MergeJoinIterator::pump

bool MergeJoinIterator::isExistence () const
{
	return _plan->_kind == (int) LEFT_SEMI
			||  _plan->_kind == (int) RIGHT_SEMI
			||  _plan->_kind == (int) LEFT_ANTI
			||  _plan->_kind == (int) RIGHT_ANTI;
} // MergeJoinIterator::isExistence

bool MergeJoinIterator::isSemi () const
{
	return _plan->_kind == (int) LEFT_SEMI  ||  _plan->_kind == (int) RIGHT_SEMI;
} // MergeJoinIterator::isSemi

bool MergeJoinIterator::preservesLeft () const
{
	return _plan->_kind == (int) LEFT_SEMI  ||  _plan->_kind == (int) LEFT_ANTI;
} // MergeJoinIterator::preservesLeft

bool MergeJoinIterator::preservesRight () const
{
	return _plan->_kind == (int) RIGHT_SEMI  ||  _plan->_kind == (int) RIGHT_ANTI;
} // MergeJoinIterator::preservesRight

void MergeJoinIterator::addPreserved (KeyFold const & fold)
{
	if (fold.count == 0)
		return;
	if (_expected.count > ~(uint64_t) 0 - fold.count)
		throw PlanError ("join pair count overflow");
	_expected.sum1 += fold.sum1;
	_expected.sum2 += fold.sum2;
	_expected.count += fold.count;
} // MergeJoinIterator::addPreserved

bool MergeJoinIterator::sameEmitKey (Record const & row, bool const isLeft) const
{
	if ( ! _emitKeySet)
		return false;
	std::vector<int> const & keys = isLeft ? _plan->_leftKeys : _plan->_rightKeys;
	uint64_t key1 = 0;
	uint64_t key2 = 0;
	hashKeys (row, keys, key1, key2);
	return key1 == _emitKey1  &&  key2 == _emitKey2;
} // MergeJoinIterator::sameEmitKey

void MergeJoinIterator::rememberEmitKey (Record const & row, bool const isLeft)
{
	std::vector<int> const & keys = isLeft ? _plan->_leftKeys : _plan->_rightKeys;
	hashKeys (row, keys, _emitKey1, _emitKey2);
	_emitKeySet = true;
} // MergeJoinIterator::rememberEmitKey

Record * MergeJoinIterator::cloneOutput (Record const & row, bool const mutate)
{
	uint64_t const bytes = (uint64_t) row.accountedBytes ();
	if ( ! room (bytes))
		throw PlanError (kFit);
	if (cs764_before_join_output != NULL)
		cs764_before_join_output ();
	mark ();
	Record * const out = row.clone ();
	try
	{
		if (mutate)
			out->setFieldText (0, "MUTATED");
		charge ((uint64_t) out->accountedBytes ());
	}
	catch (...)
	{
		delete out;
		throw;
	}
	return out;
} // MergeJoinIterator::cloneOutput

void MergeJoinIterator::dropSide (bool const isLeft)
{
	if (isLeft)
		dropLeft ();
	else
		dropRight ();
} // MergeJoinIterator::dropSide

void MergeJoinIterator::skipMatchingPreserved ()
{
	bool const left = preservesLeft ();
	while (_leftRow != NULL  &&  _rightRow != NULL
			&&  compareJoin (* _leftRow, * _rightRow, false) == 0)
		dropSide (left);
} // MergeJoinIterator::skipMatchingPreserved

Record * MergeJoinIterator::stepSide (bool const isLeft, bool const matched)
{
	bool const preserved = isLeft ? preservesLeft () : preservesRight ();
	bool keep = false;
	if (preserved)
		keep = isSemi () ? matched : ! matched;
	// Fault 18 flips SEMI and ANTI. The other side still produces nothing.
	if (preserved  &&  cs764_join_fault == 18)
		keep = ! keep;
	Record * const slot = isLeft ? _leftRow : _rightRow;
	Record * const other = isLeft ? _rightRow : _leftRow;
	bool const otherGone = other == NULL;
	if (keep  &&  cs764_join_fault == 14  &&  otherGone)
		keep = false;
	if (keep  &&  cs764_join_fault == 17  &&  sameEmitKey (* slot, isLeft))
		keep = false;
	if (keep  &&  cs764_join_fault == 1  &&  ! _dropped)
	{
		_dropped = true;
		keep = false;
	}
	if ( ! keep)
	{
		dropSide (isLeft);
		return NULL;
	}
	bool const wrong = cs764_join_fault == 19  &&  other != NULL;
	Record const & source = wrong ? * other : * slot;
	bool const mutate = cs764_join_fault == 3  &&  ! _mutated;
	Record * const out = cloneOutput (source, mutate);
	if (mutate)
		_mutated = true;
	try
	{
		if (cs764_join_fault == 2  &&  ! _duplicated)
		{
			_duplicated = true;
			mark ();
			_repeatOut = out->clone ();
			try
			{
				charge ((uint64_t) _repeatOut->accountedBytes ());
			}
			catch (...)
			{
				delete _repeatOut;
				_repeatOut = NULL;
				throw;
			}
		}
		release ((uint64_t) out->accountedBytes ());
	}
	catch (...)
	{
		dropRecord (out);
		throw;
	}
	rememberEmitKey (* slot, isLeft);
	// Fault 16 emits this preserved row once per row of the other side.
	bool const amplify = cs764_join_fault == 16  &&  other != NULL;
	if (amplify)
	{
		if (isLeft)
			_rightAdvance = true;
		else
			_leftAdvance = true;
	}
	else if (isLeft)
		_leftAdvance = true;
	else
		_rightAdvance = true;
	return out;
} // MergeJoinIterator::stepSide

Record * MergeJoinIterator::pumpExistence ()
{
	for (;;)
	{
		if (_repeatOut != NULL)
		{
			Record * const row = _repeatOut;
			_repeatOut = NULL;
			release ((uint64_t) row->accountedBytes ());
			return row;
		}
		advancePending ();
		ensureLeft ();
		ensureRight ();
		if (_leftRow == NULL  &&  _rightRow == NULL)
		{
			_expected.complete = true;
			_done = true;
			return NULL;
		}
		if (_leftRow != NULL  &&  _rightRow != NULL)
		{
			bool const firstOnly = cs764_join_fault == 5;
			int const cmp = compareJoin (* _leftRow, * _rightRow, firstOnly);
			bool const nullKey = keyNull (* _leftRow, _plan->_leftKeys)
					||  keyNull (* _rightRow, _plan->_rightKeys);
			bool const matched = cmp == 0  &&  ( ! nullKey  ||  cs764_join_fault == 4);
			if (matched  &&  cs764_join_fault == 9  &&  ! _preSkipped)
			{
				_preSkipped = true;
				skipMatchingPreserved ();
				continue;
			}
			if (matched  &&  cs764_join_fault == 7  &&  ! _didSkip)
			{
				_didSkip = true;
				skipMatchingPreserved ();
				continue;
			}
			if (matched)
			{
				bool const side = preservesLeft ();
				Record * const row = stepSide (side, true);
				if (row != NULL)
					return row;
				continue;
			}
			if (cmp < 0  ||  cmp == 0)
			{
				Record * const row = stepSide (true, false);
				if (row != NULL)
					return row;
				continue;
			}
			Record * const row = stepSide (false, false);
			if (row != NULL)
				return row;
			continue;
		}
		if (_leftRow != NULL)
		{
			Record * const row = stepSide (true, false);
			if (row != NULL)
				return row;
			continue;
		}
		Record * const row = stepSide (false, false);
		if (row != NULL)
			return row;
	}
} // MergeJoinIterator::pumpExistence

// None: the other side has no current group. Unknown: that group is still
// open in the observer, but its Record is gone, so it cannot be ordered.
// Less, Equal, and Greater are comparisons that actually ran.
enum
{
	SetCmpNone = 0,
	SetCmpUnknown = 1,
	SetCmpLess = 2,
	SetCmpEqual = 3,
	SetCmpGreater = 4
};

static bool rowHasNull (Record const & row)
{
	std::vector<TsvField> const & fields = row.tsvFields ();
	for (size_t i = 0;  i < fields.size ();  ++ i)
		if (fields [i].null)
			return true;
	return false;
} // rowHasNull

void MergeJoinIterator::noteSetAdvance (bool const isLeft, Record const * const previous,
		Record const * const now)
{
	if ( ! _setSealed  ||  previous == NULL)
		return;
	// Still inside the same full row. Duplicates do not open a new element.
	if (now != NULL  &&  previous->compare (* now) == 0)
		return;
	// The representative is the other side and it has not moved.
	if ( ! isLeft  &&  _setPresence == 1  &&  _leftRow != NULL)
		return;
	if (isLeft  &&  _setPresence == 2  &&  _rightRow != NULL)
		return;
	Record const * const other = isLeft ? _rightRow : _leftRow;
	// The other side is still on this element, so it is not finished.
	if (other != NULL  &&  previous->compare (* other) == 0)
		return;
	_setSealed = false;
	_setEmitted = false;
	_setPresence = 0;
} // MergeJoinIterator::noteSetAdvance

void MergeJoinIterator::releaseSetCursor (bool const isLeft)
{
	SetCursor & me = isLeft ? _setLeft : _setRight;
	bool const eof = me.eof;
	me = SetCursor ();
	me.eof = eof;
	// The previous Less/Equal/Greater named the group that just closed.
	_setCmp = SetCmpNone;
} // MergeJoinIterator::releaseSetCursor

void MergeJoinIterator::creditSetGroup (int const presence, uint64_t const h1,
		uint64_t const h2)
{
	bool keep = false;
	if (_plan->_kind == (int) UNION)
		keep = true;
	else if (_plan->_kind == (int) INTERSECT)
		keep = presence == 3;
	else if (_plan->_kind == (int) DIFFERENCE)
		keep = presence == 1;
	if ( ! keep)
		return;
	if (_expected.count == ~(uint64_t) 0)
		throw PlanError ("set count overflow");
	// The hash is the one representative row. It is not a sum divided by n.
	_expected.sum1 += h1;
	_expected.sum2 += h2;
	++ _expected.count;
} // MergeJoinIterator::creditSetGroup

void MergeJoinIterator::bindSetOrder (bool const installedLeft, Record const & installed)
{
	SetCursor & other = installedLeft ? _setRight : _setLeft;
	Record const * const otherRow = installedLeft ? _rightRow : _leftRow;
	if ( ! other.has)
	{
		_setCmp = SetCmpNone;
		return;
	}
	// The cursor outlived its Record, usually because that side already
	// reached EOF. Missing order is not equality and not a direction.
	if (otherRow == NULL)
	{
		_setCmp = SetCmpUnknown;
		throw PlanError ("set comparison is unknown");
	}
	int const cmp = installedLeft
			? installed.compare (* otherRow)
			: otherRow->compare (installed);
	if (cmp < 0)
		_setCmp = SetCmpLess;
	else if (cmp > 0)
		_setCmp = SetCmpGreater;
	else
	{
		_setCmp = SetCmpEqual;
		_setLeft.sawOther = true;
		_setRight.sawOther = true;
	}
} // MergeJoinIterator::bindSetOrder

void MergeJoinIterator::settleSet ()
{
	// A few groups can close from one read. The cap keeps a stuck cursor
	// from spinning; falling off it refuses to verify a partial summary.
	for (int guard = 0;  guard < 8;  ++ guard)
	{
		bool progressed = false;
		if (_setCmp == SetCmpUnknown
				&&  (_setLeft.has  ||  _setRight.has))
			throw PlanError ("set comparison is unknown");
		if (_setLeft.has  &&  _setRight.has  &&  _setCmp == SetCmpEqual)
		{
			_setLeft.sawOther = true;
			_setRight.sawOther = true;
			if (_setLeft.ended  &&  _setRight.ended)
			{
				if ( ! _setLeft.credited  &&  ! _setRight.credited)
					creditSetGroup (3, _setLeft.h1, _setLeft.h2);
				releaseSetCursor (true);
				releaseSetCursor (false);
				progressed = true;
			}
		}
		else if (_setLeft.has  &&  _setLeft.ended  &&  _setLeft.sawOther
				&&  ! _setLeft.credited)
		{
			creditSetGroup (3, _setLeft.h1, _setLeft.h2);
			_setLeft.credited = true;
			if (_setRight.has  &&  _setCmp == SetCmpEqual)
				_setRight.credited = true;
			releaseSetCursor (true);
			progressed = true;
		}
		else if (_setRight.has  &&  _setRight.ended  &&  _setRight.sawOther
				&&  ! _setRight.credited)
		{
			creditSetGroup (3, _setRight.h1, _setRight.h2);
			_setRight.credited = true;
			if (_setLeft.has  &&  _setCmp == SetCmpEqual)
				_setLeft.credited = true;
			releaseSetCursor (false);
			progressed = true;
		}
		else if (_setLeft.has  &&  _setLeft.ended  &&  ! _setLeft.credited
				&&  ! _setLeft.sawOther
				&&  ((_setRight.eof  &&  ! _setRight.has)
					||  (_setRight.has  &&  _setCmp == SetCmpLess)))
		{
			creditSetGroup (1, _setLeft.h1, _setLeft.h2);
			releaseSetCursor (true);
			progressed = true;
		}
		else if (_setRight.has  &&  _setRight.ended  &&  ! _setRight.credited
				&&  ! _setRight.sawOther
				&&  ((_setLeft.eof  &&  ! _setLeft.has)
					||  (_setLeft.has  &&  _setCmp == SetCmpGreater)))
		{
			creditSetGroup (2, _setRight.h1, _setRight.h2);
			releaseSetCursor (false);
			progressed = true;
		}
		else if (_setLeft.has  &&  _setLeft.ended  &&  _setLeft.credited)
		{
			releaseSetCursor (true);
			progressed = true;
		}
		else if (_setRight.has  &&  _setRight.ended  &&  _setRight.credited)
		{
			releaseSetCursor (false);
			progressed = true;
		}
		if ( ! progressed)
			return;
	}
	throw PlanError ("set observer fell behind");
} // MergeJoinIterator::settleSet

void MergeJoinIterator::observeSet (bool const isLeft, Record const * const previous,
		Record const * const row)
{
	SetCursor & me = isLeft ? _setLeft : _setRight;
	if (row == NULL)
	{
		me.eof = true;
		if (me.has)
			me.ended = true;
		settleSet ();
		return;
	}
	// Exact full-row compare. A fingerprint is not the equality test.
	if (me.has  &&  previous != NULL  &&  previous->compare (* row) == 0)
		return;
	if (me.has)
		me.ended = true;
	settleSet ();
	if (me.has)
	{
		SetCursor & other = isLeft ? _setRight : _setLeft;
		bool const retained = other.has  &&  other.sawOther
				&&  _setCmp == SetCmpEqual;
		if ( ! retained  &&  ! me.credited)
			throw PlanError ("set observer fell behind");
		releaseSetCursor (isLeft);
	}
	row->fingerprint (me.h1, me.h2);
	me.has = true;
	me.ended = false;
	me.sawOther = false;
	me.credited = false;
	bindSetOrder (isLeft, * row);
	settleSet ();
} // MergeJoinIterator::observeSet

void MergeJoinIterator::sealSet ()
{
	if (_setSealed)
		return;
	if (_leftRow == NULL  &&  _rightRow == NULL)
		return;
	int presence = 0;
	if (_leftRow != NULL  &&  _rightRow != NULL)
	{
		int const cmp = _leftRow->compare (* _rightRow);
		if (cmp == 0)
			presence = 3;
		else if (cmp < 0)
			presence = 1;
		else
			presence = 2;
	}
	else if (_leftRow != NULL)
		presence = 1;
	else
		presence = 2;
	_setPresence = presence;
	_setSealed = true;
	_setEmitted = false;
} // MergeJoinIterator::sealSet

Record * MergeJoinIterator::emitSet (Record const & source, bool const mutate,
		bool const advanceLeft, bool const advanceRight,
		bool const remember, bool const repeat)
{
	Record * const out = cloneOutput (source, mutate);
	try
	{
		if (repeat  &&  ! _duplicated)
		{
			_duplicated = true;
			mark ();
			_repeatOut = out->clone ();
			try
			{
				charge ((uint64_t) _repeatOut->accountedBytes ());
			}
			catch (...)
			{
				delete _repeatOut;
				_repeatOut = NULL;
				throw;
			}
		}
		release ((uint64_t) out->accountedBytes ());
	}
	catch (...)
	{
		dropRecord (out);
		throw;
	}
	if (advanceLeft)
		_leftAdvance = true;
	if (advanceRight)
		_rightAdvance = true;
	if (remember)
		_setEmitted = true;
	return out;
} // MergeJoinIterator::emitSet

void MergeJoinIterator::skipFirstSetGroup ()
{
	if (_leftRow == NULL  &&  _rightRow == NULL)
		return;
	bool dropL = false;
	bool dropR = false;
	Record const * sample = NULL;
	if (_leftRow != NULL  &&  _rightRow != NULL)
	{
		int const cmp = _leftRow->compare (* _rightRow);
		if (cmp < 0)
		{
			dropL = true;
			sample = _leftRow;
		}
		else if (cmp > 0)
		{
			dropR = true;
			sample = _rightRow;
		}
		else
		{
			dropL = true;
			dropR = true;
			sample = _leftRow;
		}
	}
	else if (_leftRow != NULL)
	{
		dropL = true;
		sample = _leftRow;
	}
	else
	{
		dropR = true;
		sample = _rightRow;
	}
	mark ();
	Record * saved = sample->clone ();
	try
	{
		charge ((uint64_t) saved->accountedBytes ());
	}
	catch (...)
	{
		delete saved;
		throw;
	}
	struct ChargedRow
	{
		MergeJoinIterator * owner;
		Record * row;
		~ChargedRow ()
		{
			if (row != NULL)
				owner->dropRecord (row);
		}
	} charged = { this, saved };
	if (dropL)
	{
		while (_leftRow != NULL  &&  _leftRow->compare (* charged.row) == 0)
			dropLeft ();
	}
	if (dropR)
	{
		while (_rightRow != NULL  &&  _rightRow->compare (* charged.row) == 0)
			dropRight ();
	}
} // MergeJoinIterator::skipFirstSetGroup

void MergeJoinIterator::skipSet ()
{
	if (_leftRow != NULL  &&  _rightRow != NULL)
	{
		int const cmp = _leftRow->compare (* _rightRow);
		if (cmp < 0)
		{
			dropLeft ();
			// Fault 28 advances the other side once. The observer already
			// saw that row in readSide and does not use this flag.
			if (cs764_join_fault == 28  &&  ! _didSkip)
			{
				_didSkip = true;
				dropRight ();
			}
		}
		else if (cmp > 0)
			dropRight ();
		else
			dropLeft ();
		return;
	}
	if (_leftRow != NULL)
		dropLeft ();
	else if (_rightRow != NULL)
		dropRight ();
} // MergeJoinIterator::skipSet

Record * MergeJoinIterator::pumpSet ()
{
	for (;;)
	{
		if (_repeatOut != NULL)
		{
			Record * const row = _repeatOut;
			_repeatOut = NULL;
			release ((uint64_t) row->accountedBytes ());
			return row;
		}
		advancePending ();
		ensureLeft ();
		ensureRight ();
		if (_leftRow == NULL  &&  _rightRow == NULL)
		{
			// An ended group with no confirmed order must not become a match.
			if (_setCmp == SetCmpUnknown
					||  (_setLeft.has  &&  ! _setLeft.credited)
					||  (_setRight.has  &&  ! _setRight.credited))
				throw PlanError ("set comparison is unknown");
			if (_setLeft.has)
				releaseSetCursor (true);
			if (_setRight.has)
				releaseSetCursor (false);
			_expected.complete = true;
			_done = true;
			return NULL;
		}
		int const fault = cs764_join_fault;
		// Fault 30 drops the left row once before classification, even when
		// the left row is greater. The observer does not look at this flag.
		if (fault == 30  &&  ! _setBlindDrop)
		{
			_setBlindDrop = true;
			dropLeft ();
			continue;
		}
		// Fault 29 drops the first merge group before the reducer seals it.
		// readSide has already handed those rows to the observer.
		if (fault == 29  &&  ! _preSkipped)
		{
			_preSkipped = true;
			skipFirstSetGroup ();
			continue;
		}
		// Reducer classification only. It does not update the expected summary.
		sealSet ();
		int realCmp = 0;
		if (_leftRow != NULL  &&  _rightRow != NULL)
			realCmp = _leftRow->compare (* _rightRow);
		else if (_leftRow != NULL)
			realCmp = -1;
		else
			realCmp = 1;
		bool const both = _leftRow != NULL  &&  _rightRow != NULL;
		bool const nullSplit = fault == 4  &&  both  &&  realCmp == 0
				&&  (rowHasNull (* _leftRow)  ||  rowHasNull (* _rightRow));
		bool const firstOnly = fault == 5  &&  both  &&  realCmp != 0
				&&  _leftRow->compareColumn (0, * _rightRow, 0) == 0;
		bool emit = false;
		if (_plan->_kind == (int) UNION)
			emit = true;
		else if (_plan->_kind == (int) INTERSECT)
			emit = _setPresence == 3;
		else if (_plan->_kind == (int) DIFFERENCE)
			emit = _setPresence == 1;
		if (fault == 21  &&  _setPresence == 2)
			emit = false;
		if (fault == 25  &&  _plan->_kind == (int) DIFFERENCE)
			emit = _setPresence == 2;
		if (fault == 14  &&  (_leftRow == NULL  ||  _rightRow == NULL))
			emit = false;
		if (fault == 4  &&  nullSplit  &&  _plan->_kind == (int) INTERSECT)
			emit = false;
		if (fault == 4  &&  nullSplit  &&  _plan->_kind == (int) DIFFERENCE)
			emit = true;
		if (firstOnly)
			emit = true;
		if (fault == 26  &&  _setPresence == 1)
			emit = true;
		if (fault == 22  &&  _setPresence == 3  &&  realCmp == 0)
			emit = true;
		if (fault == 24  &&  realCmp == 0)
		{
			dropLeft ();
			dropRight ();
			continue;
		}
		if (fault == 24  &&  realCmp < 0)
			emit = true;
		if (_setEmitted  &&  fault != 26  &&  fault != 22  &&  fault != 24)
			emit = false;
		if (fault == 26  &&  _setPresence != 1)
			emit = _plan->_kind == (int) DIFFERENCE ? _setPresence == 1 : emit;
		if (emit  &&  fault == 9  &&  ! _preSkipped)
		{
			_preSkipped = true;
			_setEmitted = true;
			emit = false;
		}
		if (emit  &&  fault == 1  &&  ! _dropped)
		{
			_dropped = true;
			_setEmitted = true;
			emit = false;
		}
		if (fault == 27  &&  ! _setDisordered  &&  both  &&  realCmp < 0)
		{
			_setDisordered = true;
			return emitSet (* _rightRow, false, false, true, false, false);
		}
		// NULL equals NULL for the observer. This fault emits the two copies.
		if (nullSplit  &&  _plan->_kind == (int) UNION  &&  ! _duplicated)
			return emitSet (* _leftRow, false, true, true, true, true);
		if (firstOnly  &&  emit)
		{
			// The other full row is a different element. Drop it without
			// patching the summary; the observer already recorded it.
			if (realCmp < 0)
				dropRight ();
			else
				dropLeft ();
			bool const mutate = fault == 3  &&  ! _mutated;
			if (mutate)
				_mutated = true;
			bool const repeat = (fault == 2  &&  ! _duplicated)
					||  (fault == 20  &&  _setPresence == 3  &&  ! _duplicated);
			Record const & lesser = realCmp < 0 ? * _leftRow : * _rightRow;
			return emitSet (lesser, mutate, realCmp < 0, realCmp > 0, true, repeat);
		}
		if ( ! emit)
		{
			skipSet ();
			continue;
		}
		bool const remember = fault != 22  &&  fault != 26
				&&  ! (fault == 24  &&  realCmp < 0);
		bool const repeat = (fault == 2  &&  ! _duplicated)
				||  (fault == 20  &&  _setPresence == 3  &&  ! _duplicated);
		bool const mutate = fault == 3  &&  ! _mutated;
		if (mutate)
			_mutated = true;
		Record const & source = (_setPresence == 2  &&  _rightRow != NULL)
				? * _rightRow : * _leftRow;
		bool advanceLeft = source.columns () == (_leftRow != NULL ? _leftRow->columns () : -1)
				&&  _leftRow != NULL  &&  & source == _leftRow;
		bool advanceRight = _rightRow != NULL  &&  & source == _rightRow;
		if (fault == 22  &&  realCmp == 0)
		{
			advanceLeft = true;
			advanceRight = true;
		}
		return emitSet (source, mutate, advanceLeft, advanceRight, remember, repeat);
	}
} // MergeJoinIterator::pumpSet

bool MergeJoinIterator::pullReplay ()
{
	if (_replayHold != NULL)
		return true;
	if (_reader == NULL  ||  _reader->remaining () == 0)
		return false;
	mark ();
	Record * row = _reader->next ();
	if (row == NULL)
		return false;
	try
	{
		charge ((uint64_t) row->accountedBytes ());
	}
	catch (...)
	{
		delete row;
		throw;
	}
	_replayHold = row;
	return true;
} // MergeJoinIterator::pullReplay

int MergeJoinIterator::forecastConcat (uint64_t & bytes)
{
	// Faults, set operations, and existence joins do not have a concatenated
	// size here. The caller reports Unknown and does not build that output.
	if (cs764_join_fault != 0  ||  _plan->_setOperation  ||  isExistence ())
		return -1;
	if (_repeatOut != NULL)
	{
		bytes = (uint64_t) _repeatOut->accountedBytes ();
		return 1;
	}
	if (_queuedPos < _queuedCount  &&  _queued [_queuedPos] != NULL)
	{
		bytes = (uint64_t) _queued [_queuedPos]->accountedBytes ();
		return 1;
	}
	for (int guard = 0;  guard < 1000000;  ++ guard)
	{
		if (_done)
			return 0;
		if (_emitting)
		{
			// A spill inside advanceLeft clears the vector and rewinds the
			// reader. Judge that mode again. A second advanceLeft would
			// skip the left row whose pairs have not been emitted.
			if (_spilling)
			{
				if (pullReplay ()  &&  _leftRow != NULL)
				{
					if ( ! reducerMatch (* _leftRow, * _replayHold))
					{
						dropRecord (_replayHold);
						_replayHold = NULL;
						continue;
					}
					bytes = outputBytesFor (* _leftRow, * _replayHold);
					return bytes == ~(uint64_t) 0 ? -1 : 1;
				}
				if (advanceLeft ())
					continue;
				closeGroup ();
				_skipGroup = false;
				_emitting = false;
				continue;
			}
			while (_index < _group.size ()  &&  _group [_index] == NULL)
				++ _index;
			if (_index < _group.size ()  &&  _leftRow != NULL)
			{
				bytes = outputBytesFor (* _leftRow, * _group [_index]);
				return bytes == ~(uint64_t) 0 ? -1 : 1;
			}
			if (advanceLeft ())
				continue;
			closeGroup ();
			_skipGroup = false;
			_emitting = false;
			continue;
		}
		advancePending ();
		ensureLeft ();
		ensureRight ();
		if (_leftRow == NULL  &&  _rightRow == NULL)
			return 0;
		if (_leftRow != NULL  &&  _rightRow != NULL)
		{
			int const cmp = compareJoin (* _leftRow, * _rightRow, false);
			bool const nullKey = keyNull (* _leftRow, _plan->_leftKeys)
					||  keyNull (* _rightRow, _plan->_rightKeys);
			if (cmp == 0  &&  ! nullKey)
			{
				bytes = outputBytesFor (* _leftRow, * _rightRow);
				return bytes == ~(uint64_t) 0 ? -1 : 1;
			}
			if (cmp < 0  ||  cmp == 0)
			{
				if ( ! keepUnmatchedLeft ())
				{
					dropLeft ();
					continue;
				}
				bytes = nullPadBytes (* _leftRow, true);
				return bytes == ~(uint64_t) 0 ? -1 : 1;
			}
			if ( ! keepUnmatchedRight ())
			{
				dropRight ();
				continue;
			}
			bytes = nullPadBytes (* _rightRow, false);
			return bytes == ~(uint64_t) 0 ? -1 : 1;
		}
		if (_leftRow != NULL)
		{
			if ( ! keepUnmatchedLeft ())
			{
				dropLeft ();
				continue;
			}
			bytes = nullPadBytes (* _leftRow, true);
			return bytes == ~(uint64_t) 0 ? -1 : 1;
		}
		if (_rightRow != NULL)
		{
			if ( ! keepUnmatchedRight ())
			{
				dropRight ();
				continue;
			}
			bytes = nullPadBytes (* _rightRow, false);
			return bytes == ~(uint64_t) 0 ? -1 : 1;
		}
	}
	return -1;
} // MergeJoinIterator::forecastConcat

InputPeek MergeJoinIterator::peekNext (uint64_t const room)
{
	if (_failed)
		throw PlanError ("join failed");
	if (_outputHold != NULL)
	{
		uint64_t const bytes = (uint64_t) _outputHold->accountedBytes ();
		if (bytes > room)
			return InputPeek::needRoom ();
		return InputPeek::known (bytes);
	}
	if (_done)
		return InputPeek::eof ();
	if (room == 0)
		return InputPeek::needRoom ();
	uint64_t bound = 0;
	int const forecast = forecastConcat (bound);
	// No room is large enough to justify building an unsized output.
	if (forecast < 0)
		return InputPeek::unknown ();
	if (forecast == 0)
		return InputPeek::eof ();
	// The concatenated row is not allocated until it fits. A known upper
	// bound may be larger than room; that report does not retain the row.
	if (bound > room)
		return InputPeek::needRoom ();
	Record * const row = next ();
	if (row == NULL)
		return InputPeek::eof ();
	uint64_t const bytes = (uint64_t) row->accountedBytes ();
	try
	{
		charge (bytes);
	}
	catch (...)
	{
		delete row;
		throw;
	}
	_outputHold = row;
	if (bytes > room)
		return InputPeek::needRoom ();
	return InputPeek::known (bytes);
} // MergeJoinIterator::peekNext

Record * MergeJoinIterator::next ()
{
	TRACE (false);
	if (_outputHold != NULL)
	{
		Record * const held = _outputHold;
		_outputHold = NULL;
		release ((uint64_t) held->accountedBytes ());
		return held;
	}
	if (_done)
		return NULL;
	if (_failed)
		throw PlanError ("join failed");
	mark ();
	try
	{
		if (_plan->_setOperation)
			return pumpSet ();
		if (isExistence ())
			return pumpExistence ();
		return pump ();
	}
	catch (...)
	{
		_failed = true;
		_expected.failed = true;
		_expected.complete = false;
		throw;
	}
} // MergeJoinIterator::next
