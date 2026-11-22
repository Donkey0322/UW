#include <dirent.h>
#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <string>

#include "Sort.h"
#include <MemHierarchy.h>
#include "RunStore.h"

// Set by the allocation test before init(). The engine leaves it null.
// Phase 1 is inside the child. Phase 0 is a peek returning: do not adopt.
// A prefetch that peek retained still belongs to the child. Phase 2 is
// next() returning: adopt the record now handed to this sort. Phase 3 is
// a witness's private copy and is not part of this budget.
extern "C" void (* cs764_alloc_phase_hook) (int) = NULL;

// The allocation test arms this so the next temporary-directory assignment
// throws. Production leaves it null. The hook runs before that assignment
// and must not itself create the directory.
extern "C" void (* cs764_before_temp_dir_assign) () = NULL;

static void childAllocPhase (int const phase)
{
	if (cs764_alloc_phase_hook != NULL)
		cs764_alloc_phase_hook (phase);
} // childAllocPhase

// Phase 4 is this object only. The constructor's own allocations run after
// the phase returns to 0, so they stay in the working set.
void * SortIterator::operator new (size_t const bytes)
{
	childAllocPhase (4);
	try
	{
		void * const pointer = ::operator new (bytes);
		childAllocPhase (0);
		return pointer;
	}
	catch (...)
	{
		childAllocPhase (0);
		throw;
	}
} // SortIterator::operator new

void SortIterator::operator delete (void * const pointer) noexcept
{
	::operator delete (pointer);
} // SortIterator::operator delete

struct ChildPhase
{
	explicit ChildPhase (int const leaving) : _leaving (leaving)
	{
		childAllocPhase (1);
	}
	~ChildPhase () { childAllocPhase (_leaving); }
	int _leaving;
}; // struct ChildPhase

static int g_liveSorts = 0;
static size_t g_loadPointerReallocs = 0;

namespace
{

class IteratorOwner
{
public:
	explicit IteratorOwner (Iterator * const iterator) : _iterator (iterator) {}
	~IteratorOwner () { delete _iterator; }
	Iterator * get () const { return _iterator; }
	void release () { _iterator = NULL; }
private:
	Iterator * _iterator;
}; // class IteratorOwner

} // namespace

// mkdtemp rewrites XXXXXX in place, so the directory string length is the
// length of this template. ensure () assigns that text onto a default string.
static int formatTempDirectory (char * const buf, size_t const n)
{
	return snprintf (buf, n, "/tmp/cs764-exsort-%ld-XXXXXX", (long) getpid ());
} // formatTempDirectory

class TempSpace
{
public:
	TempSpace () : _seq (0), _ready (false) {}
	~TempSpace () { removeAll (); }
	std::string const & directory () const { return _dir; }

	// The directory is created on the first call. Paths of finished runs are
	// not retained: a deleted run's name can be rebuilt from this sequence
	// number, and removeAll () unlinks whatever is still in the directory.
	uint64_t nextSeq ()
	{
		ensure ();
		uint64_t const seq = _seq;
		++ _seq;
		return seq;
	}

	void steal (TempSpace & other)
	{
		removeAll ();
		_dir.swap (other._dir);
		_seq = other._seq;
		_ready = other._ready;
		other._seq = 0;
		other._ready = false;
	}

	void removeAll ()
	{
		if (_ready  &&  ! _dir.empty ())
		{
			DIR * const dir = opendir (_dir.c_str ());
			if (dir != NULL)
			{
				while (dirent * ent = readdir (dir))
				{
					if (strcmp (ent->d_name, ".") == 0
							|| strcmp (ent->d_name, "..") == 0)
						continue;
					char path [512];
					int const wrote = snprintf (path, sizeof path, "%s/%s",
							_dir.c_str (), ent->d_name);
					if (wrote > 0  &&  (size_t) wrote < sizeof path)
						unlink (path);
				}
				closedir (dir);
			}
			rmdir (_dir.c_str ());
		}
		_dir.clear ();
		_ready = false;
		_seq = 0;
	}

private:
	void ensure ()
	{
		if (_ready)
			return;
		char tmpl [256];
		int const wrote = formatTempDirectory (tmpl, sizeof tmpl);
		if (wrote < 0  ||  (size_t) wrote >= sizeof tmpl)
			throw PlanError ("cannot create sort temporary directory");
		if (mkdtemp (tmpl) == NULL)
			throw PlanError ("cannot create sort temporary directory");
		try
		{
			if (cs764_before_temp_dir_assign != NULL)
				cs764_before_temp_dir_assign ();
			_dir = tmpl;
		}
		catch (...)
		{
			rmdir (tmpl);
			throw;
		}
		_ready = true;
	}

	std::string _dir;
	uint64_t _seq;
	bool _ready;
}; // class TempSpace

// Creates one temporary directory and drops it. Used to fail the assignment
// after mkdtemp without depending on a full sort spill.
extern "C" void cs764_probe_temp_directory ()
{
	TempSpace temps;
	temps.nextSeq ();
} // cs764_probe_temp_directory

// One manifest record. The file is the list of live runs. Only a fan-in
// window of these is resident while merging.
struct DiskRun
{
	uint64_t seq;
	uint64_t order;
	uint64_t rows;
	uint32_t fixedSize;
	uint32_t columns;
	uint32_t tsv;
}; // struct DiskRun

struct Cursor
{
	RunReader * reader;
	Record * row;
	uint64_t order;
	uint64_t rowBytes;

	Cursor () : reader (NULL), row (NULL), order (0), rowBytes (0) {}
}; // struct Cursor

class Batch
{
public:
	~Batch () { clear (); }

	void clear ()
	{
		for (size_t i = 0;  i < rows.size ();  ++ i)
		{
			delete rows [i];
			rows [i] = NULL;
		}
		rows.clear ();
		forgetRows ();
		// clear () does not free the pointer buffer. pointerBytes stays
		// charged until releasePointerBuffer () actually drops that capacity.
	}
	// Drop row metadata after the records are gone. The pointer buffer's
	// charge is separate and survives until that capacity is released.
	void forgetRows ()
	{
		recordBytes = 0;
		minRow = 0;
		maxRow = 0;
		maxKey = 0;
		maxOutput = 0;
		tsvKind = -1;
		any = false;
	}
	void note (uint64_t const bytes, int const kind, uint64_t const key,
			uint64_t const output)
	{
		if ( ! any  ||  bytes < minRow)
			minRow = bytes;
		if ( ! any  ||  bytes > maxRow)
			maxRow = bytes;
		if ( ! any  ||  key > maxKey)
			maxKey = key;
		if ( ! any  ||  output > maxOutput)
			maxOutput = output;
		if (tsvKind < 0)
			tsvKind = kind;
		any = true;
	}

	std::vector<Record *> rows;
	uint64_t recordBytes;
	uint64_t pointerBytes;
	uint64_t order;
	uint64_t minRow;
	uint64_t maxRow;
	uint64_t maxKey;
	uint64_t maxOutput;
	int tsvKind;
	bool any;

	Batch ()
		: recordBytes (0), pointerBytes (0), order (0),
		  minRow (0), maxRow (0), maxKey (0), maxOutput (0),
		  tsvKind (-1), any (false) {}
}; // class Batch

uint64_t addSaturating (uint64_t const left, uint64_t const right, bool & overflow)
{
	if (left > ~(uint64_t) 0 - right)
	{
		overflow = true;
		return ~(uint64_t) 0;
	}
	return left + right;
} // addSaturating

size_t growCap (size_t const cap, size_t const need)
{
	if (cap >= need)
		return cap;
	size_t grown = (cap == 0) ? 1 : cap;
	while (grown < need)
	{
		if (grown > (~(size_t) 0) / 2)
			return need;
		grown *= 2;
	}
	return grown;
} // growCap

uint64_t auxiliaryBytes (size_t const n)
{
	if (n < 2)
		return 0;
	return (uint64_t) n * (uint64_t) sizeof (Record *);
} // auxiliaryBytes

struct SortIterator::SortExternal
{
	TempSpace temps;
	std::vector<Cursor> cursors;
	std::vector<size_t> heap;

	~SortExternal ()
	{
		for (size_t i = 0;  i < cursors.size ();  ++ i)
		{
			delete cursors [i].row;
			cursors [i].row = NULL;
			delete cursors [i].reader;
			cursors [i].reader = NULL;
		}
	}
}; // SortIterator::SortExternal

SortPlan::SortPlan (Plan * const input)
	: _input (input), _keys (), _outputKeys (), _mode (PLAIN), _counted (ALL_ROWS),
	  _countFault (CountFaultNone), _legacy (true), _defect (SortOk),
	  _finishedComparisons (0), _finishedFieldComparisons (0)
{
	TRACE (false);
} // SortPlan::SortPlan

SortPlan::SortPlan (Plan * const input, std::vector<int> const & keys,
		SortMode const mode, int const counted)
try
	: _input (input), _keys (keys), _outputKeys (), _mode (mode), _counted (counted),
	  _countFault (CountFaultNone), _legacy (false), _defect (SortOk),
	  _finishedComparisons (0), _finishedFieldComparisons (0)
{
	TRACE (false);
	if (_mode != PLAIN  &&  _mode != DISTINCT  &&  _mode != COUNT)
	{
		char message [160];
		snprintf (message, sizeof message, "SortPlan mode %d counted %d is not implemented",
				(int) _mode, _counted);
		throw PlanError (message);
	}
	if (_mode == PLAIN  &&  _keys.empty ())
		throw PlanError ("sort requires at least one key");

	int const columns = _input->columnCount ();
	for (size_t i = 0;  i < _keys.size ();  ++ i)
	{
		if (_keys [i] < 0  ||  (columns >= 0  &&  _keys [i] >= columns))
			throw PlanError ("invalid sort key");
	}
	if (_mode == DISTINCT)
	{
		// Duplicate removal is of the whole row. A key list that skips a
		// column would keep an arbitrary copy of the other fields.
		if (columns < 0)
			throw PlanError ("DISTINCT requires a known column count");
		if ((int) _keys.size () != columns)
			throw PlanError ("DISTINCT requires every column as a key");
		for (int column = 0;  column < columns;  ++ column)
		{
			bool found = false;
			for (size_t i = 0;  i < _keys.size ();  ++ i)
			{
				if (_keys [i] == column)
					found = true;
			}
			if ( ! found)
				throw PlanError ("DISTINCT requires every column as a key");
		}
	}
	if (_mode == COUNT)
	{
		requireCountPlan (_keys, _counted, columns);
		_outputKeys = countOutputKeys (_keys.size ());
	}
}
catch (...)
{
	// The constructor does not finish, so ~SortPlan will not delete input.
	delete input;
	throw;
} // SortPlan::SortPlan

SortPlan::~SortPlan ()
{
	TRACE (false);
	delete _input;
} // SortPlan::~SortPlan

Iterator * SortPlan::init () const
{
	TRACE (false);
	return new SortIterator (this);
} // SortPlan::init

int SortPlan::columnCount () const
{
	if (_mode == COUNT)
		return (int) _keys.size () + 1;
	return _input->columnCount ();
} // SortPlan::columnCount

SortIterator::SortIterator (SortPlan const * const plan) :
	_plan (plan),
	_consumed (0), _produced (0), _output (0),
	_comparisons (0), _fieldComparisons (0),
	_runGenComparisons (0), _mergeComparisons (0),
	_initialRuns (0), _mergeRounds (0),
	_fanIn (0), _fanInLimit (0),
	_bytesWritten (0), _bytesRead (0),
	_distinctComparisons (0), _removed (0), _holdBytes (0),
	_hold (NULL), _emitNext (NULL), _emitCharged (false),
	_distinctFinished (false), _defectUsed (false),
	_observed (false), _observedHash1 (0), _observedHash2 (0),
	_accounted (0), _peakAccounted (0),
	_dirAccounted (0), _dirNoted (false),
	_countingMerge (false),
	_inputSummary (NULL),
	_external (NULL),
	_countKey (NULL), _countKeyBytes (0),
	_groupComparisons (0), _groupCount (0), _groupRows (0),
	_groupsEmitted (0), 	_countOpen (false), _countEof (false),
	_countFaultUsed (false),
	_loadAccountedCalls (0)
{
	TRACE (false);

	// build () either finishes the members or throws after its own locals
	// have released records and temporary files. g_liveSorts stays unchanged
	// until that succeeds, because a throwing constructor does not run this
	// destructor.
	try
	{
		build ();
	}
	catch (...)
	{
		for (size_t i = 0;  i < _rows.size ();  ++ i)
		{
			delete _rows [i];
			_rows [i] = NULL;
		}
		_rows.clear ();
		delete _external;
		_external = NULL;
		delete _inputSummary;
		_inputSummary = NULL;
		throw;
	}
	++ g_liveSorts;
} // SortIterator::SortIterator

SortIterator::~SortIterator ()
{
	TRACE (false);
	-- g_liveSorts;

	// Slots below _produced were handed to the caller, who must delete them.
	// Delete only the records the caller never took. The auxiliary array is
	// already gone and never owned these records.
	for (size_t i = 0;  i < _produced && i < _rows.size ();  ++ i)
		DebugAssert (_rows [i] == NULL);

	for (size_t i = _produced;  i < _rows.size ();  ++ i)
	{
		delete _rows [i];
		_rows [i] = NULL;
	}

	if (_external != NULL)
	{
		for (size_t i = 0;  i < _external->cursors.size ();  ++ i)
			if (_external->cursors [i].reader != NULL)
				_bytesRead += _external->cursors [i].reader->bytesRead ();
	}
	delete _external;
	_external = NULL;
	if (_hold != NULL)
	{
		releaseAccounted (_holdBytes);
		delete _hold;
		_hold = NULL;
		_holdBytes = 0;
	}
	if (_emitNext != NULL)
	{
		if (_emitCharged)
			releaseAccounted ((uint64_t) _emitNext->accountedBytes ());
		delete _emitNext;
		_emitNext = NULL;
	}
	if (_countKey != NULL)
	{
		releaseAccounted (_countKeyBytes);
		delete _countKey;
		_countKey = NULL;
		_countKeyBytes = 0;
	}

	_plan->_finishedComparisons = _comparisons;
	_plan->_finishedFieldComparisons = _fieldComparisons;
	delete _inputSummary;
	_inputSummary = NULL;

	printStats ();

	traceprintf ("produced %lu of %lu rows\n",
			(unsigned long) (_produced),
			(unsigned long) (_consumed));
} // SortIterator::~SortIterator

namespace
{

template <typename Before>
void heapSiftUp (std::vector<size_t> & heap, size_t pos, Before before)
{
	while (pos > 0)
	{
		size_t const parent = (pos - 1) / 2;
		if ( ! before (heap [pos], heap [parent]))
			break;
		size_t const tmp = heap [pos];
		heap [pos] = heap [parent];
		heap [parent] = tmp;
		pos = parent;
	}
} // heapSiftUp

template <typename Before>
void heapSiftDown (std::vector<size_t> & heap, size_t pos, Before before)
{
	for (;;)
	{
		size_t const left = pos * 2 + 1;
		size_t const right = left + 1;
		size_t best = pos;
		if (left < heap.size ()  &&  before (heap [left], heap [best]))
			best = left;
		if (right < heap.size ()  &&  before (heap [right], heap [best]))
			best = right;
		if (best == pos)
			break;
		size_t const tmp = heap [pos];
		heap [pos] = heap [best];
		heap [best] = tmp;
		pos = best;
	}
} // heapSiftDown

} // namespace

static bool distinctEmitDefect (SortDefect const defect)
{
	return defect == SortDistinctOmit
			||  defect == SortDistinctRepeat
			||  defect == SortDistinctMutate
			||  defect == SortDistinctDisorder;
} // distinctEmitDefect

Record * SortIterator::pullSorted (bool & charged)
{
	TRACE (false);
	charged = false;

	if (_external == NULL)
	{
		if (_produced >= _rows.size ())
			return NULL;

		Record * const row = _rows [_produced];
		_rows [_produced] = NULL;  // caller owns it; do not keep a dangling alias
		++ _produced;
		charged = true;
		return row;
	}

	if (_external->heap.empty ())
		return NULL;

	size_t const best = _external->heap [0];
	_external->heap [0] = _external->heap.back ();
	_external->heap.pop_back ();
	auto const before = [&] (size_t const left, size_t const right) -> bool
	{
		Cursor & a = _external->cursors [left];
		Cursor & b = _external->cursors [right];
		int const cmp = compareRows (* a.row, * b.row);
		if (cmp != 0)
			return cmp < 0;
		return a.order < b.order;
	};
	if ( ! _external->heap.empty ())
		heapSiftDown (_external->heap, 0, before);

	Cursor & chosen = _external->cursors [best];
	Record * const out = chosen.row;
	uint64_t const outBytes = chosen.rowBytes;
	chosen.row = NULL;
	chosen.rowBytes = 0;

	// out stays charged until the replacement record, if any, is charged.
	// Both objects are alive across that allocation. The caller's delete of
	// out happens after this return, which is after the peak has been recorded.
	Record * incoming = NULL;
	try
	{
		incoming = chosen.reader->next ();
	}
	catch (...)
	{
		releaseAccounted (outBytes);
		delete out;
		throw;
	}
	if (incoming != NULL)
	{
		uint64_t const bytes = (uint64_t) incoming->accountedBytes ();
		if ( ! charge (bytes))
		{
			delete incoming;
			releaseAccounted (outBytes);
			delete out;
			throw PlanError ("minimum merge working set does not fit in MEMORY_SIZE");
		}
		chosen.row = incoming;
		chosen.rowBytes = bytes;
		_external->heap.push_back (best);
		heapSiftUp (_external->heap, _external->heap.size () - 1, before);
	}
	else if (chosen.reader != NULL)
	{
		_bytesRead += chosen.reader->bytesRead ();
		delete chosen.reader;
		chosen.reader = NULL;
		releaseAccounted ((uint64_t) sizeof (RunReader) + (uint64_t) HDD_PAGE_SIZE);
	}

	releaseAccounted (outBytes);
	// Count every ordered row, including one DISTINCT later drops.
	// producedCount stays the cursor into the sorted stream. outputCount
	// is the number of rows handed to the caller.
	++ _produced;
	return out;
} // SortIterator::pullSorted

bool SortIterator::sameAsHold (Record const & row)
{
	if (_hold == NULL)
		return false;
	std::vector<int> const * const keys = _plan->_legacy ? NULL : & _plan->_keys;
	return _hold->compareKeys (row, keys, NULL) == 0;
} // SortIterator::sameAsHold

void SortIterator::retainHold (Record const & row)
{
	Record * const copy = row.clone ();
	uint64_t const bytes = (uint64_t) copy->accountedBytes ();
	if ( ! charge (bytes))
	{
		delete copy;
		throw PlanError ("distinct state does not fit in MEMORY_SIZE");
	}
	if (_hold != NULL)
		releaseAccounted (_holdBytes);
	delete _hold;
	_hold = copy;
	_holdBytes = bytes;
} // SortIterator::retainHold

void SortIterator::releaseHold ()
{
	if (_hold == NULL)
		return;
	releaseAccounted (_holdBytes);
	delete _hold;
	_hold = NULL;
	_holdBytes = 0;
} // SortIterator::releaseHold

void SortIterator::finishDistinct ()
{
	if (_distinctFinished)
		return;
	_distinctFinished = true;
	releaseHold ();
	// A throw while a row was still owned leaves the summaries unfinished.
	if (_sortedRun.failed  ||  _distinctRun.failed)
		return;
	_sortedRun.complete = true;
	_distinctRun.complete = true;
} // SortIterator::finishDistinct

void SortIterator::observeOrdered (Record const & row)
{
	// Armed tests throw here, where the encoded-row temporary used to be
	// allocated. The hashes themselves do not allocate.
	Record::failArmedAlloc (Record::AllocFailSummary);
	uint64_t hash1 = 0;
	uint64_t hash2 = 0;
	row.fingerprint (hash1, hash2);
	_sortedRun.sum1 += hash1;
	_sortedRun.sum2 += hash2;
	++ _sortedRun.count;
	// Adjacent uniqueness follows the previous ordered row, not the reducer.
	if ( ! _observed  ||  hash1 != _observedHash1  ||  hash2 != _observedHash2)
	{
		_distinctRun.sum1 += hash1;
		_distinctRun.sum2 += hash2;
		++ _distinctRun.count;
	}
	_observed = true;
	_observedHash1 = hash1;
	_observedHash2 = hash2;
} // SortIterator::observeOrdered

bool SortIterator::reducerDrops (Record const & row, int const fullCmp)
{
	if (_hold == NULL)
		return false;
	if (_plan->_defect == SortDistinctFirstColumn)
	{
		// One column, and only for the rows that are emitted. The summary
		// above has already been updated from the full-row fingerprint.
		std::vector<int> onlyFirst (1, 0);
		++ _distinctComparisons;
		return _hold->compareKeys (row, & onlyFirst, NULL) == 0;
	}
	return fullCmp == 0;
} // SortIterator::reducerDrops

SortIterator::OutputRow::OutputRow (SortIterator * const self, Record * const row,
		bool const charged)
	: _self (self), _row (row), _charged (charged)
{
} // SortIterator::OutputRow::OutputRow

SortIterator::OutputRow::~OutputRow ()
{
	if (_row == NULL)
		return;
	if (_charged)
		_self->releaseAccounted ((uint64_t) _row->accountedBytes ());
	delete _row;
	_row = NULL;
	_charged = false;
} // SortIterator::OutputRow::~OutputRow

Record * SortIterator::OutputRow::handoff ()
{
	Record * const row = _row;
	_row = NULL;
	_charged = false;
	return row;
} // SortIterator::OutputRow::handoff

Record * SortIterator::nextDistinctBody ()
{
	if (_emitNext != NULL)
	{
		Record * const row = _emitNext;
		_emitNext = NULL;
		if (_emitCharged)
			releaseAccounted ((uint64_t) row->accountedBytes ());
		_emitCharged = false;
		++ _output;
		return row;
	}

	for (;;)
	{
		bool charged = false;
		Record * const pulled = pullSorted (charged);
		if (pulled == NULL)
		{
			if (_emitNext != NULL)
			{
				Record * const late = _emitNext;
				_emitNext = NULL;
				if (_emitCharged)
					releaseAccounted ((uint64_t) late->accountedBytes ());
				_emitCharged = false;
				++ _output;
				return late;
			}
			finishDistinct ();
			return NULL;
		}

		OutputRow owned (this, pulled, charged);
		observeOrdered (* owned.get ());
		int fullCmp = -1;
		if (_hold != NULL)
		{
			++ _distinctComparisons;
			std::vector<int> const * const keys = _plan->_legacy ? NULL : & _plan->_keys;
			fullCmp = _hold->compareKeys (* owned.get (), keys, NULL);
		}
		if (fullCmp > 0)
			throw PlanError ("sorted output is not ordered");
		if (reducerDrops (* owned.get (), fullCmp))
		{
			++ _removed;
			continue;
		}

		if ( ! owned.charged ())
		{
			if ( ! charge ((uint64_t) owned.get ()->accountedBytes ()))
				throw PlanError ("distinct state does not fit in MEMORY_SIZE");
			owned.setCharged (true);
		}
		retainHold (* owned.get ());

		SortDefect const defect = _plan->_defect;
		if ( ! _defectUsed  &&  distinctEmitDefect (defect))
		{
			_defectUsed = true;
			if (defect == SortDistinctOmit)
				continue;
			if (defect == SortDistinctMutate)
				owned.get ()->setFieldText (0, "MUTATED");
			if (defect == SortDistinctRepeat)
			{
				Record * const again = owned.get ()->clone ();
				uint64_t const bytes = (uint64_t) again->accountedBytes ();
				if ( ! charge (bytes))
				{
					delete again;
					throw PlanError ("distinct state does not fit in MEMORY_SIZE");
				}
				_emitNext = again;
				_emitCharged = true;
			}
			if (defect == SortDistinctDisorder)
			{
				_emitCharged = owned.charged ();
				_emitNext = owned.handoff ();
				continue;
			}
		}

		if (owned.charged ())
			releaseAccounted ((uint64_t) owned.get ()->accountedBytes ());
		++ _output;
		return owned.handoff ();
	}
} // SortIterator::nextDistinctBody

Record * SortIterator::nextDistinct ()
{
	if (_sortedRun.failed  ||  _distinctRun.failed)
		throw PlanError ("distinct summary failed");
	try
	{
		return nextDistinctBody ();
	}
	catch (...)
	{
		_sortedRun.failed = true;
		_distinctRun.failed = true;
		throw;
	}
} // SortIterator::nextDistinct

void SortIterator::releaseCountKey ()
{
	if (_countKey == NULL)
		return;
	releaseAccounted (_countKeyBytes);
	delete _countKey;
	_countKey = NULL;
	_countKeyBytes = 0;
} // SortIterator::releaseCountKey

void SortIterator::adoptCountKey (Record * const key)
{
	// Drop the previous key before charging the new one. The output row, if
	// any, already owns the previous group's columns.
	if (_countKey != NULL)
	{
		releaseAccounted (_countKeyBytes);
		delete _countKey;
		_countKey = NULL;
		_countKeyBytes = 0;
	}
	uint64_t const bytes = (uint64_t) key->accountedBytes ();
	if ( ! charge (bytes))
	{
		delete key;
		throw PlanError ("count state does not fit in MEMORY_SIZE");
	}
	_countKey = key;
	_countKeyBytes = bytes;
} // SortIterator::adoptCountKey

void SortIterator::addGroupRow (Record const & row)
{
	if (countRowContributes (row, _plan->_counted, _plan->_countFault))
		bumpCount (_groupCount);
	++ _groupRows;
	if (_plan->_countFault == CountFaultOverflow  &&  _groupRows == 1)
		_groupCount = ~(uint64_t) 0;
} // SortIterator::addGroupRow

Record * SortIterator::closeGroup (bool const atEnd)
{
	CountFault const fault = _plan->_countFault;
	if (countSkip (_groupCount, fault, atEnd))
		return NULL;
	uint64_t const shown = countShown (_groupCount, fault, _groupsEmitted);
	Record * const out = countMakeOutput (* _countKey, shown);
	uint64_t const bytes = (uint64_t) out->accountedBytes ();
	if ( ! charge (bytes))
	{
		delete out;
		throw PlanError ("count state does not fit in MEMORY_SIZE");
	}
	++ _groupsEmitted;
	return out;
} // SortIterator::closeGroup

Record * SortIterator::handoffCount (OutputRow & owned, bool const atEnd)
{
	if (owned.get () == NULL)
		return NULL;
	CountFault const fault = _plan->_countFault;
	if ( ! _countFaultUsed  &&  fault == CountFaultMutate)
	{
		_countFaultUsed = true;
		owned.get ()->setFieldText (0, "MUTATED");
	}
	if ( ! _countFaultUsed  &&  fault == CountFaultRepeat)
	{
		_countFaultUsed = true;
		Record * const again = owned.get ()->clone ();
		uint64_t const bytes = (uint64_t) again->accountedBytes ();
		if ( ! charge (bytes))
		{
			delete again;
			throw PlanError ("count state does not fit in MEMORY_SIZE");
		}
		_emitNext = again;
		_emitCharged = true;
	}
	if ( ! _countFaultUsed  &&  fault == CountFaultDisorder  &&  ! atEnd)
	{
		_countFaultUsed = true;
		_emitCharged = true;
		_emitNext = owned.handoff ();
		return NULL;
	}
	releaseAccounted ((uint64_t) owned.get ()->accountedBytes ());
	++ _output;
	return owned.handoff ();
} // SortIterator::handoffCount

Record * SortIterator::nextCountBody ()
{
	if (_emitNext != NULL)
	{
		Record * const row = _emitNext;
		_emitNext = NULL;
		if (_emitCharged)
			releaseAccounted ((uint64_t) row->accountedBytes ());
		_emitCharged = false;
		++ _output;
		return row;
	}
	if (_countEof)
	{
		countObserveFinish (_obs, _sortedRun, _aggregateRun);
		return NULL;
	}

	std::vector<int> const & keys = _plan->_keys;
	for (;;)
	{
		bool charged = false;
		Record * const raw = pullSorted (charged);
		if (raw == NULL)
		{
			if ( ! _countOpen)
			{
				_countEof = true;
				countObserveFinish (_obs, _sortedRun, _aggregateRun);
				return NULL;
			}
			Record * const out = closeGroup (true);
			OutputRow emitted (this, out, out != NULL);
			_countOpen = false;
			releaseCountKey ();
			_countEof = true;
			if (emitted.get () == NULL)
			{
				countObserveFinish (_obs, _sortedRun, _aggregateRun);
				return NULL;
			}
			return handoffCount (emitted, true);
		}
		if ( ! charged)
		{
			if ( ! charge ((uint64_t) raw->accountedBytes ()))
			{
				delete raw;
				throw PlanError ("count state does not fit in MEMORY_SIZE");
			}
			charged = true;
		}
		OutputRow owned (this, raw, true);
		countObserveRow (_obs, * raw, keys, _plan->_counted, _sortedRun, _aggregateRun);
		if ( ! _countOpen)
		{
			adoptCountKey (countProject (* raw, keys));
			_groupCount = 0;
			_groupRows = 0;
			_countOpen = true;
			addGroupRow (* raw);
			continue;
		}
		++ _groupComparisons;
		int const cmp = countClassify (* _countKey, * raw, keys, _plan->_countFault);
		if (cmp > 0)
			throw PlanError ("sorted output is not ordered");
		if (cmp == 0)
		{
			addGroupRow (* raw);
			continue;
		}
		Record * const out = closeGroup (false);
		// Own the output before the next key is allocated. Then drop the old
		// key so its bytes are free for that allocation.
		OutputRow emitted (this, out, out != NULL);
		releaseCountKey ();
		adoptCountKey (countProject (* raw, keys));
		_groupCount = 0;
		_groupRows = 0;
		addGroupRow (* raw);
		if (emitted.get () == NULL)
			continue;
		Record * const handed = handoffCount (emitted, false);
		if (handed == NULL)
			continue;
		return handed;
	}
} // SortIterator::nextCountBody

Record * SortIterator::nextCount ()
{
	if (_sortedRun.failed  ||  _aggregateRun.failed)
		throw PlanError ("count summary failed");
	try
	{
		return nextCountBody ();
	}
	catch (...)
	{
		_sortedRun.failed = true;
		_aggregateRun.failed = true;
		throw;
	}
} // SortIterator::nextCount

Record * SortIterator::next ()
{
	TRACE (false);
	// Output allocations belong to this sort. A caller that set a scratch
	// phase (a join reading its child) must not inherit the replacement row.
	childAllocPhase (0);
	if (_plan->_mode == DISTINCT)
		return nextDistinct ();
	if (_plan->_mode == COUNT)
		return nextCount ();

	bool charged = false;
	Record * const row = pullSorted (charged);
	(void) charged;
	return row;
} // SortIterator::next

InputPeek SortIterator::peekNext (uint64_t const room)
{
	(void) room;
	if (_plan->_mode == COUNT)
	{
		// The next aggregate row is not known until the group ends, and the
		// child's row size is not this operator's output size.
		if (_emitNext != NULL)
			return InputPeek::known ((uint64_t) _emitNext->accountedBytes ());
		if (_countEof  &&  _emitNext == NULL)
			return InputPeek::eof ();
		return InputPeek::unknown ();
	}
	if (_plan->_mode == DISTINCT  &&  _emitNext != NULL)
		return InputPeek::known ((uint64_t) _emitNext->accountedBytes ());
	if (_external == NULL)
	{
		if (_produced >= _rows.size ())
			return InputPeek::eof ();
		if (_plan->_mode == DISTINCT  &&  sameAsHold (* _rows [_produced]))
			return InputPeek::unknown ();
		return InputPeek::known ((uint64_t) _rows [_produced]->accountedBytes ());
	}
	if (_external->heap.empty ())
		return InputPeek::eof ();
	Cursor const & top = _external->cursors [_external->heap [0]];
	if (_plan->_mode == DISTINCT  &&  top.row != NULL  &&  sameAsHold (* top.row))
		return InputPeek::unknown ();
	return InputPeek::known (top.rowBytes);
} // SortIterator::peekNext

RowCount SortIterator::inputCount () const
{
	return _consumed;
} // SortIterator::inputCount

RowCount SortIterator::outputCount () const
{
	return _output;
} // SortIterator::outputCount

RowCount SortIterator::producedCount () const
{
	return _produced;
} // SortIterator::producedCount

WitnessRun const * SortIterator::sortedSummary () const
{
	if (_plan->_mode != DISTINCT  &&  _plan->_mode != COUNT)
		return NULL;
	return & _sortedRun;
} // SortIterator::sortedSummary

WitnessRun const * SortIterator::distinctSummary () const
{
	if (_plan->_mode != DISTINCT)
		return NULL;
	return & _distinctRun;
} // SortIterator::distinctSummary

WitnessRun const * SortIterator::aggregateSummary () const
{
	if (_plan->_mode != COUNT)
		return NULL;
	return & _aggregateRun;
} // SortIterator::aggregateSummary

uint64_t SortIterator::comparisonCount () const
{
	return _comparisons;
} // SortIterator::comparisonCount

uint64_t SortIterator::fieldComparisonCount () const
{
	return _fieldComparisons;
} // SortIterator::fieldComparisonCount

int SortIterator::compareRows (Record const & left, Record const & right)
{
	// One call is one key tuple, however many columns it looks at.
	++ _comparisons;
	if (_countingMerge)
		++ _mergeComparisons;
	else
		++ _runGenComparisons;
	uint64_t fields = 0;
	std::vector<int> const * const keys = _plan->_legacy ? NULL : & _plan->_keys;
	int const cmp = left.compareKeys (right, keys, & fields);
	_fieldComparisons += fields;
	return cmp;
} // SortIterator::compareRows

void SortIterator::applyDefect ()
{
	if (_plan->_defect == SortOk  ||  _rows.empty ())
		return;
	if (distinctEmitDefect (_plan->_defect)
			||  _plan->_defect == SortDistinctFirstColumn)
		return;

	try
	{
	if (_plan->_defect == SortDropLast)
	{
		releaseAccounted ((uint64_t) _rows.back ()->accountedBytes ());
		delete _rows.back ();
		_rows.pop_back ();
		_consumed = (RowCount) _rows.size ();
		_output = _consumed;
		return;
	}

	if (_plan->_defect == SortMutateNonKey)
	{
		int const column = _rows [0]->columns () > 1 ? 1 : 0;
		_rows [0]->setFieldText (column, "MUTATED");
		return;
	}

	// Swap two rows whose keys differ. compareKeys here is not counted:
	// this is a test defect, not part of the sort.
	std::vector<int> const * const keys = _plan->_legacy ? NULL : & _plan->_keys;
	for (size_t i = 1;  i < _rows.size ();  ++ i)
	{
		if (_rows [0]->compareKeys (* _rows [i], keys, NULL) != 0)
		{
			Record * const tmp = _rows [0];
			_rows [0] = _rows [i];
			_rows [i] = tmp;
			return;
		}
	}
	}
	catch (...)
	{
		for (size_t i = 0;  i < _rows.size ();  ++ i)
		{
			delete _rows [i];
			_rows [i] = NULL;
		}
		_rows.clear ();
		throw;
	}
} // SortIterator::applyDefect

void SortIterator::materializeDefect ()
{
	std::vector<Record *> gathered;
	try
	{
		for (;;)
		{
			Record * const row = next ();
			if (row == NULL)
				break;
			// next () handed the row off and dropped its charge. The defect
			// editor releases that charge again when it deletes a row, so
			// put the row back on the ledger first.
			uint64_t const bytes = (uint64_t) row->accountedBytes ();
			if ( ! charge (bytes))
			{
				delete row;
				throw PlanError ("minimum spill working set does not fit in MEMORY_SIZE");
			}
			gathered.push_back (row);
		}
	}
	catch (...)
	{
		for (size_t i = 0;  i < gathered.size ();  ++ i)
		{
			releaseAccounted ((uint64_t) gathered [i]->accountedBytes ());
			delete gathered [i];
			gathered [i] = NULL;
		}
		throw;
	}

	delete _external;
	_external = NULL;
	_rows.swap (gathered);
	_produced = 0;
	_consumed = (RowCount) _rows.size ();
	_output = _consumed;
	applyDefect ();
} // SortIterator::materializeDefect

int SortIterator::liveCount ()
{
	return g_liveSorts;
} // SortIterator::liveCount

size_t SortIterator::loadPointerReallocations ()
{
	return g_loadPointerReallocs;
} // SortIterator::loadPointerReallocations

// Bottom-up stable merge sort of the record pointers.
//
// Time: O(N log N) comparisons and pointer moves.
// Extra space: one auxiliary array of N Record pointers, allocated once and
// reused for every merge. That is N * sizeof(Record*), not another copy of
// the records. The array aliases _rows; it is not a second owner, and it is
// released when this function returns, before the caller starts consuming.
//
// A merge of a+b records performs at most a+b-1 comparisons. Each pass covers
// disjoint merges, so a pass performs at most N-1 comparisons. There are
// ceil(log2(N)) passes for N >= 2. Therefore
//
//     comparisons <= (N - 1) * ceil(log2(N))    for N >= 2
//     comparisons == 0                          for N < 2
//
// log2(N!) is the information-theoretic lower bound on the worst-case number
// of comparisons needed to sort N distinct keys. One run of this sort is not
// required to equal that number: some inputs use fewer comparisons, and the
// worst input for this algorithm can use more, up to the bound above.
void SortIterator::sortRows (std::vector<Record *> & rows)
{
	size_t const n = rows.size ();
	if (n < 2)
		return;

	uint64_t auxAccounted = auxiliaryBytes (n);
	if (auxAccounted != 0  &&  ! charge (auxAccounted))
		throw PlanError ("minimum spill working set does not fit in MEMORY_SIZE");

	try
	{
	std::vector<Record *> aux;
	aux.reserve (n);
	if ((uint64_t) aux.capacity () * (uint64_t) sizeof (Record *) > auxAccounted)
	{
		uint64_t const extra = (uint64_t) aux.capacity () * (uint64_t) sizeof (Record *)
				- auxAccounted;
		if ( ! charge (extra))
			throw PlanError ("minimum spill working set does not fit in MEMORY_SIZE");
		auxAccounted += extra;
	}
	aux.resize (n, (Record *) NULL);

	size_t width = 1;
	while (width < n)
	{
		size_t left = 0;
		while (left < n)
		{
			// Bounds stay inside the array without a wrapping size_t add.
			size_t const mid = (width <= n - left) ? left + width : n;
			size_t const right = (width <= (n - left) / 2)
					? left + (width * 2) : n;
			mergeRange (rows, aux, left, mid, right);
			if (right >= n)
				break;
			left = right;
		}
		if (width > n / 2)
			break;
		width *= 2;
	}

	for (size_t i = 0;  i < aux.size ();  ++ i)
		aux [i] = NULL;
	}
	catch (...)
	{
		if (auxAccounted != 0)
			releaseAccounted (auxAccounted);
		throw;
	}
	if (auxAccounted != 0)
		releaseAccounted (auxAccounted);
} // SortIterator::sortRows

void SortIterator::mergeRange (std::vector<Record *> & rows,
		std::vector<Record *> & aux,
		size_t const left, size_t const mid, size_t const right)
{
	if (mid <= left  ||  right <= mid)
		return;

	for (size_t i = left;  i < right;  ++ i)
		aux [i] = rows [i];

	size_t i = left;
	size_t j = mid;
	size_t k = left;
	while (i < mid  &&  j < right)
	{
		// Count only comparisons performed by the sort itself.
		int const cmp = compareRows (* aux [i], * aux [j]);
		if (cmp <= 0)
			rows [k ++] = aux [i ++];  // stable: the earlier record wins ties
		else
			rows [k ++] = aux [j ++];
	}
	while (i < mid)
		rows [k ++] = aux [i ++];
	while (j < right)
		rows [k ++] = aux [j ++];

	for (size_t t = left;  t < right;  ++ t)
		aux [t] = NULL;
} // SortIterator::mergeRange

// log2(N!) = sum_{k=2..N} log2(k). N < 2 yields 0 so callers can skip
// a ratio instead of dividing by zero. This is a reference value, not a
// target each input is expected to hit.
static double log2Factorial (RowCount const n)
{
	if (n < 2)
		return 0.0;

	double sum = 0.0;
	for (RowCount k = 2;  k <= n;  ++ k)
		sum += log ((double) k) / log (2.0);
	return sum;
} // log2Factorial

void SortIterator::printStats () const
{
	// N is the number of rows sorted, before DISTINCT drops any of them.
	double const lower = log2Factorial (_consumed);
	fprintf (stderr,
			"sort-stats input=%lu output=%lu produced=%lu comparisons=%lu log2_n_factorial=%.10f\n",
			(unsigned long) _consumed,
			(unsigned long) _output,
			(unsigned long) _produced,
			(unsigned long) _comparisons,
			lower);
	if (_consumed >= 2  &&  lower > 0.0)
		fprintf (stderr,
				"sort-stats-ratio comparisons_over_log2_n_factorial=%.10f\n",
				(double) _comparisons / lower);
	if (_plan->_mode == DISTINCT)
		fprintf (stderr,
				"sort-stats-distinct input=%lu output=%lu removed=%lu distinct_comparisons=%lu\n",
				(unsigned long) _consumed,
				(unsigned long) _output,
				(unsigned long) _removed,
				(unsigned long) _distinctComparisons);
	if (_plan->_mode == COUNT)
		fprintf (stderr,
				"sort-stats-count input=%lu output=%lu group_comparisons=%lu\n",
				(unsigned long) _consumed,
				(unsigned long) _output,
				(unsigned long) _groupComparisons);
	fprintf (stderr, "sort-stats-fields field_comparisons=%lu\n",
			(unsigned long) _fieldComparisons);
	fprintf (stderr,
			"sort-stats-note log2(N!) is the information-theoretic lower bound on the "
			"worst-case number of comparisons for sorting N distinct keys. A single run "
			"need not equal it. The ratio is omitted when N < 2 to avoid division by zero. "
			"comparisons counts one key tuple. field_comparisons counts columns examined "
			"inside those tuples and does not include witness checks.\n");
	fprintf (stderr,
			"sort-stats-external runs=%lu merge_rounds=%lu fan_in=%lu fan_in_limit=%lu\n",
			(unsigned long) _initialRuns,
			(unsigned long) _mergeRounds,
			(unsigned long) _fanIn,
			(unsigned long) _fanInLimit);
	fprintf (stderr,
			"sort-stats-external-comparisons run_generation=%lu merge=%lu\n",
			(unsigned long) _runGenComparisons,
			(unsigned long) _mergeComparisons);
	fprintf (stderr,
			"sort-stats-external-io write_bytes=%lu read_bytes=%lu\n",
			(unsigned long) _bytesWritten,
			(unsigned long) _bytesRead);
	fprintf (stderr,
			"sort-stats-external-memory peak_accounted=%lu budget=%lu\n",
			(unsigned long) _peakAccounted,
			(unsigned long) MEMORY_SIZE);
	fprintf (stderr,
			"sort-stats-external-note merge_rounds is a pass that merges two or more runs. "
			"The final next() pass counts only when it merges. Zero runs means the input "
			"stayed in memory. Run metadata is a disk manifest, not a resident list of every run. "
			"write_bytes and read_bytes are fread and fwrite bytes, not physical disk transfers. "
			"peak_accounted is this SortIterator's operator-new working set, including buffer "
			"overlap while a container grows, and is not process RSS.\n");
	fflush (stderr);
} // SortIterator::printStats

bool SortIterator::charge (uint64_t const bytes)
{
	if (bytes > (uint64_t) MEMORY_SIZE)
		return false;
	if (_accounted > (uint64_t) MEMORY_SIZE - bytes)
		return false;
	_accounted += bytes;
	if (_accounted > _peakAccounted)
		_peakAccounted = _accounted;
	return true;
} // SortIterator::charge

void SortIterator::releaseAccounted (uint64_t const bytes)
{
	if (bytes > _accounted)
		throw PlanError ("accounted memory was released past zero");
	_accounted -= bytes;
} // SortIterator::releaseAccounted

void SortIterator::requireCharge (uint64_t const bytes, char const * const problem)
{
	if (bytes != 0  &&  ! charge (bytes))
		throw PlanError (problem);
} // SortIterator::requireCharge

uint64_t SortIterator::memoryBudget () const
{
	return (uint64_t) MEMORY_SIZE;
} // SortIterator::memoryBudget

static char const * const kSpillProblem =
		"minimum spill working set does not fit in MEMORY_SIZE";
static char const * const kMergeProblem =
		"minimum merge working set does not fit in MEMORY_SIZE";
static char const * const kRecordProblem =
		"a record does not fit in MEMORY_SIZE";

static uint64_t stringHeapBytes (std::string const & text)
{
	char const * const data = text.data ();
	char const * const object = reinterpret_cast <char const *> (& text);
	if (data >= object  &&  data < object + sizeof text)
		return 0;
	return (uint64_t) text.capacity () + 1;
} // stringHeapBytes

static uint64_t writerCost ()
{
	return (uint64_t) sizeof (RunWriter) + (uint64_t) HDD_PAGE_SIZE;
} // writerCost

// libc++ alternate little-endian recommendation for a string of exactly n
// characters: align the allocation to 8 and keep the terminator. This is the
// heap size, capacity() + 1, not a measurement from one process.
static uint64_t recommendedStringHeap (size_t const n)
{
	size_t const minCap = 23;
	if (n < minCap)
		return 0;
	if (n > ~(size_t) 0 - 8)
		return ~(uint64_t) 0;
	size_t const boundary = 8;
	size_t guess = (n + 1 + (boundary - 1)) & ~(size_t) (boundary - 1);
	if (guess == 0)
		return ~(uint64_t) 0;
	guess -= 1;
	if (guess == minCap)
		guess += 1;
	if (guess == ~(size_t) 0)
		return ~(uint64_t) 0;
	return (uint64_t) guess + 1;
} // recommendedStringHeap

// Heap bytes of assigning the mkdtemp path onto a default string. A short
// string grows to max(length, 2 * capacity()) and then uses the recommendation
// above. The XXXXXX substitution does not change the length.
static uint64_t plannedDirectoryHeap ()
{
	char tmpl [256];
	int const wrote = formatTempDirectory (tmpl, sizeof tmpl);
	if (wrote < 0  ||  (size_t) wrote >= sizeof tmpl)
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
} // plannedDirectoryHeap

static uint64_t readerCost ()
{
	return (uint64_t) sizeof (RunReader) + (uint64_t) HDD_PAGE_SIZE;
} // readerCost

static void formatLeaf (char * const buf, size_t const n,
		std::string const & dir, char const * const leaf)
{
	int const wrote = snprintf (buf, n, "%s/%s", dir.c_str (), leaf);
	if (wrote < 0  ||  (size_t) wrote >= n)
		throw PlanError ("cannot create sort temporary directory");
} // formatLeaf

static void formatRun (char * const buf, size_t const n,
		std::string const & dir, uint64_t const seq)
{
	int const wrote = snprintf (buf, n, "%s/run-%llu.bin",
			dir.c_str (), (unsigned long long) seq);
	if (wrote < 0  ||  (size_t) wrote >= n)
		throw PlanError ("cannot create sort temporary directory");
} // formatRun

static void putRaw (FILE * const file, void const * const data, size_t const n,
		uint64_t & bytes)
{
	if (n == 0)
		return;
	if (fwrite (data, 1, n, file) != n)
		throw PlanError ("cannot write run");
	bytes += (uint64_t) n;
} // putRaw

static void putU32m (FILE * const file, uint32_t const value, uint64_t & bytes)
{
	unsigned char raw [4];
	raw [0] = (unsigned char) (value & 0xff);
	raw [1] = (unsigned char) ((value >> 8) & 0xff);
	raw [2] = (unsigned char) ((value >> 16) & 0xff);
	raw [3] = (unsigned char) ((value >> 24) & 0xff);
	putRaw (file, raw, 4, bytes);
} // putU32m

static void putU64m (FILE * const file, uint64_t const value, uint64_t & bytes)
{
	unsigned char raw [8];
	for (int i = 0;  i < 8;  ++ i)
		raw [i] = (unsigned char) ((value >> (8 * i)) & 0xff);
	putRaw (file, raw, 8, bytes);
} // putU64m

static uint32_t loadU32 (unsigned char const * const raw)
{
	return (uint32_t) raw [0]
			| ((uint32_t) raw [1] << 8)
			| ((uint32_t) raw [2] << 16)
			| ((uint32_t) raw [3] << 24);
} // loadU32

static uint64_t loadU64 (unsigned char const * const raw)
{
	uint64_t value = 0;
	for (int i = 0;  i < 8;  ++ i)
		value |= (uint64_t) raw [i] << (8 * i);
	return value;
} // loadU64

// Stack buffer for the FILE. fclose happens before this object dies, so the
// buffer is not used after it is gone. Destructor close does not throw.
class ManifestFile
{
public:
	ManifestFile (char const * const path, bool const writing)
		: _file (NULL), _bytes (0), _writing (writing)
	{
		_file = fopen (path, writing ? "w+b" : "rb");
		if (_file == NULL)
			throw PlanError (writing ? "cannot write run" : "cannot read run");
		if (setvbuf (_file, _buffer, _IOFBF, sizeof _buffer) != 0)
		{
			fclose (_file);
			_file = NULL;
			throw PlanError (writing ? "cannot write run" : "cannot read run");
		}
	}
	~ManifestFile ()
	{
		if (_file != NULL)
		{
			fclose (_file);
			_file = NULL;
		}
	}
	void closeOk ()
	{
		if (_file == NULL)
			return;
		if (_writing  &&  fflush (_file) != 0)
		{
			fclose (_file);
			_file = NULL;
			throw PlanError ("cannot write run");
		}
		if (fclose (_file) != 0)
		{
			_file = NULL;
			throw PlanError (_writing ? "cannot write run" : "cannot read run");
		}
		_file = NULL;
	}
	uint64_t bytes () const { return _bytes; }
	void write (DiskRun const & run)
	{
		putU64m (_file, run.seq, _bytes);
		putU64m (_file, run.order, _bytes);
		putU64m (_file, run.rows, _bytes);
		putU32m (_file, run.fixedSize, _bytes);
		putU32m (_file, run.columns, _bytes);
		putU32m (_file, run.tsv, _bytes);
	}
	bool read (DiskRun & run)
	{
		unsigned char raw [36];
		size_t const got = fread (raw, 1, sizeof raw, _file);
		_bytes += (uint64_t) got;
		if (got == 0)
		{
			if (ferror (_file))
				throw PlanError ("cannot read run");
			return false;
		}
		if (got != sizeof raw)
			throw PlanError ("truncated run");
		run.seq = loadU64 (raw);
		run.order = loadU64 (raw + 8);
		run.rows = loadU64 (raw + 16);
		run.fixedSize = loadU32 (raw + 24);
		run.columns = loadU32 (raw + 28);
		run.tsv = loadU32 (raw + 32);
		return true;
	}
private:
	FILE * _file;
	char _buffer [256];
	uint64_t _bytes;
	bool _writing;
}; // class ManifestFile

static void appendManifest (TempSpace & temps, DiskRun const & run, uint64_t & written)
{
	char path [512];
	formatLeaf (path, sizeof path, temps.directory (), "manifest.bin");
	FILE * const file = fopen (path, "ab");
	if (file == NULL)
		throw PlanError ("cannot write run");
	char buffer [256];
	if (setvbuf (file, buffer, _IOFBF, sizeof buffer) != 0)
	{
		fclose (file);
		throw PlanError ("cannot write run");
	}
	uint64_t bytes = 0;
	bool closed = false;
	try
	{
		putU64m (file, run.seq, bytes);
		putU64m (file, run.order, bytes);
		putU64m (file, run.rows, bytes);
		putU32m (file, run.fixedSize, bytes);
		putU32m (file, run.columns, bytes);
		putU32m (file, run.tsv, bytes);
		if (fflush (file) != 0)
			throw PlanError ("cannot write run");
		if (fclose (file) != 0)
		{
			closed = true;
			throw PlanError ("cannot write run");
		}
		closed = true;
	}
	catch (...)
	{
		if ( ! closed)
			fclose (file);
		throw;
	}
	written += bytes;
} // appendManifest

static uint64_t countManifest (TempSpace const & temps, uint64_t & readBytes)
{
	char path [512];
	formatLeaf (path, sizeof path, temps.directory (), "manifest.bin");
	ManifestFile in (path, false);
	uint64_t count = 0;
	DiskRun run;
	while (in.read (run))
		++ count;
	readBytes += in.bytes ();
	in.closeOk ();
	return count;
} // countManifest

bool SortIterator::fitsAt (uint64_t const base, uint64_t const extra) const
{
	if (extra > (uint64_t) MEMORY_SIZE  ||  base > (uint64_t) MEMORY_SIZE)
		return false;
	return base <= (uint64_t) MEMORY_SIZE - extra;
} // SortIterator::fitsAt

// Upper bound used only when a source did not report per-column heaps.
// Every string heap is charged to the key. That is exact when every column
// is a key or nothing is on the heap. It is not a refusal of a row whose
// columns were measured: a long non-key value must not be treated as key state.
static void projectTsv (int inputColumns, size_t const keyCols, uint64_t const rowBytes,
		uint64_t & keyBytes, uint64_t & outputBytes)
{
	uint64_t const field = (uint64_t) sizeof (TsvField);
	uint64_t const record = (uint64_t) sizeof (Record);
	if (inputColumns < (int) keyCols)
		inputColumns = (int) keyCols;
	if (inputColumns < 1)
		inputColumns = 1;
	keyBytes = ~(uint64_t) 0;
	outputBytes = ~(uint64_t) 0;
	if ((uint64_t) inputColumns > ~(uint64_t) 0 / field)
		return;
	if (keyCols > ~(uint64_t) 0 / field)
		return;
	uint64_t const prefix = record + (uint64_t) inputColumns * field;
	uint64_t heap = 0;
	if (rowBytes > prefix)
		heap = rowBytes - prefix;
	uint64_t const keyObjects = record + (uint64_t) keyCols * field;
	if (heap > ~(uint64_t) 0 - keyObjects)
		return;
	keyBytes = keyObjects + heap;
	if (keyBytes > ~(uint64_t) 0 - field)
		return;
	outputBytes = keyBytes + field;
} // projectTsv

// A fixed record's payload becomes one TSV string. The count field is short.
static void projectFixed (uint64_t const rowBytes, uint64_t & keyBytes,
		uint64_t & outputBytes)
{
	uint64_t const record = (uint64_t) sizeof (Record);
	uint64_t const field = (uint64_t) sizeof (TsvField);
	size_t width = 0;
	if (rowBytes > record)
	{
		uint64_t const payload = rowBytes - record;
		width = payload > (uint64_t) ~(size_t) 0 ? ~(size_t) 0 : (size_t) payload;
	}
	keyBytes = Record::plannedTsvBytes (1, & width, NULL);
	if (keyBytes > ~(uint64_t) 0 - field)
		outputBytes = ~(uint64_t) 0;
	else
		outputBytes = keyBytes + field;
} // projectFixed

static void upperCountSizes (int const inputColumns, size_t const keyCols,
		uint64_t const rowBytes, int const tsvKind,
		uint64_t & keyBytes, uint64_t & outputBytes)
{
	uint64_t tsvKey = 0;
	uint64_t tsvOutput = 0;
	uint64_t fixedKey = 0;
	uint64_t fixedOutput = 0;
	projectTsv (inputColumns, keyCols, rowBytes, tsvKey, tsvOutput);
	projectFixed (rowBytes, fixedKey, fixedOutput);
	bool const useFixed = tsvKind == 0
			||  (tsvKind < 0  &&  (fixedKey > tsvKey
					||  (fixedKey == tsvKey  &&  fixedOutput > tsvOutput)));
	if (useFixed)
	{
		keyBytes = fixedKey;
		outputBytes = fixedOutput;
		return;
	}
	keyBytes = tsvKey;
	outputBytes = tsvOutput;
} // upperCountSizes

// Key and output from the columns that were actually measured. Only key
// columns contribute string heap. False when the preview did not name them.
static bool exactFromPreview (std::vector<int> const & keys, RowPreview const & row,
		uint64_t & keyBytes, uint64_t & outputBytes)
{
	keyBytes = ~(uint64_t) 0;
	outputBytes = ~(uint64_t) 0;
	if ( ! row.heapsKnown  ||  ! row.layoutKnown)
		return false;
	if ( ! row.tsv)
	{
		projectFixed (row.bytes, keyBytes, outputBytes);
		return keyBytes != ~(uint64_t) 0;
	}
	uint64_t const field = (uint64_t) sizeof (TsvField);
	if (keys.size () > ~(uint64_t) 0 / field)
		return false;
	uint64_t heap = 0;
	for (size_t i = 0;  i < keys.size ();  ++ i)
	{
		int const column = keys [i];
		if (column < 0  ||  column >= row.columns  ||  row.columnHeap == NULL)
			return false;
		uint64_t const columnHeap = row.columnHeap [column];
		if (columnHeap > ~(uint64_t) 0 - heap)
			return false;
		heap += columnHeap;
	}
	uint64_t const objects = (uint64_t) sizeof (Record) + (uint64_t) keys.size () * field;
	if (heap > ~(uint64_t) 0 - objects)
		return false;
	keyBytes = objects + heap;
	if (keyBytes > ~(uint64_t) 0 - field)
		return false;
	outputBytes = keyBytes + field;
	return true;
} // exactFromPreview

static bool exactFromPeek (std::vector<int> const & keys, InputPeek const & peek,
		uint64_t & keyBytes, uint64_t & outputBytes)
{
	RowPreview row;
	row.bytes = peek.bytes;
	row.columnHeap = peek.columnHeap;
	row.columns = peek.columns;
	row.heapsKnown = peek.heapsKnown;
	row.layoutKnown = peek.layoutKnown;
	row.tsv = peek.tsv;
	return exactFromPreview (keys, row, keyBytes, outputBytes);
} // exactFromPeek

// base is the resident set after the pointer buffer has grown and after the
// auxiliary array has been released: every row still charged, plus the
// pointer buffer. Opening the first group copies one key while those rows
// are live. The first group change deletes one consumed row, then builds
// the output beside the key that is still live. The next key is allocated
// only after that key is released, so the two keys are not added. The
// current raw row is already inside base. The writer is a different moment.
bool SortIterator::countFinishFits (uint64_t const base, uint64_t const minRow,
		uint64_t const maxKey, uint64_t const maxOutput) const
{
	if (_plan->_mode != COUNT  ||  maxKey == 0)
		return true;
	if ( ! fitsAt (base, maxKey))
		return false;
	if (minRow > base)
		return false;
	uint64_t const held = base - minRow;
	if (maxKey > ~(uint64_t) 0 - maxOutput)
		return false;
	return fitsAt (held, maxKey + maxOutput);
} // SortIterator::countFinishFits

// base is the accounted total as if the record being considered is already
// charged and the pointer buffer is still its current allocation. Growth
// overlap, the auxiliary array, and the spill writer are checked as separate
// moments, because those buffers are not live together. The directory path
// is allocated on the first spill, after the auxiliary array is released and
// before the writer, and it stays live with the writer. COUNT then asks
// whether the post-sort resident set, base plus the pointer growth, can
// finish the aggregation. That check does not add the auxiliary array or
// the writer, and it does not scan the batch: min, max key, and max output
// are the committed metadata plus this incoming row only.
bool SortIterator::canAdd (Batch const & batch, uint64_t const base,
		bool const withWriter, uint64_t const incoming, bool projectionKnown,
		uint64_t incomingKey, uint64_t incomingOutput) const
{
	size_t const oldCap = batch.rows.capacity ();
	size_t const newCount = batch.rows.size () + 1;
	size_t const newCap = growCap (oldCap, newCount);
	uint64_t const overlap = (newCap > oldCap)
			? (uint64_t) newCap * (uint64_t) sizeof (Record *) : 0;
	uint64_t const delta = (newCap > oldCap)
			? (uint64_t) (newCap - oldCap) * (uint64_t) sizeof (Record *) : 0;
	uint64_t const sortExtra = delta + auxiliaryBytes (newCount);
	if (overlap != 0  &&  ! fitsAt (base, overlap))
		return false;
	if ( ! fitsAt (base, sortExtra))
		return false;
	if (withWriter)
	{
		uint64_t const reserved = directoryReserve ();
		if (reserved > (uint64_t) MEMORY_SIZE)
			return false;
		uint64_t const writeExtra = delta + writerCost () + reserved;
		if (writeExtra < reserved  ||  ! fitsAt (base, writeExtra))
			return false;
	}
	if (_plan->_mode != COUNT)
		return true;
	bool overflow = false;
	uint64_t const resident = addSaturating (base, delta, overflow);
	if (overflow)
		return false;
	if (incoming == 0  &&  ! batch.any)
		return true;
	int const columns = _plan->_input->columnCount ();
	bool const projectionMissing = incoming != 0  &&  ! projectionKnown;
	// A partial key can be smaller than the row heap. All-key rows cannot.
	bool const partialKey = columns > 0
			&&  (size_t) columns > _plan->_keys.size ();
	if (projectionMissing)
	{
		int kind = batch.tsvKind;
		if (kind < 0  &&  columns != 1)
			kind = 1;
		upperCountSizes (columns, _plan->_keys.size (), incoming, kind,
				incomingKey, incomingOutput);
	}
	uint64_t minRow = batch.any ? batch.minRow : incoming;
	if (batch.any  &&  incoming != 0  &&  incoming < minRow)
		minRow = incoming;
	uint64_t maxKey = batch.maxKey;
	uint64_t maxOutput = batch.maxOutput;
	if (incoming != 0)
	{
		if (incomingKey > maxKey)
			maxKey = incomingKey;
		if (incomingOutput > maxOutput)
			maxOutput = incomingOutput;
	}
	if (countFinishFits (resident, minRow, maxKey, maxOutput))
		return true;
	// The bound charged every string heap to the key. Missing that bound
	// does not prove a partial key fails. The sort checks above already
	// accepted the record, so the caller loads it and measures the real
	// projection. Batch metadata is still updated only when that row is
	// committed. An all-key bound is exact and stays a refusal.
	if (projectionMissing  &&  partialKey)
		return true;
	return false;
} // SortIterator::canAdd

bool SortIterator::incomingFits (Batch const & batch, uint64_t const bytes,
		bool const withWriter, bool const projectionKnown,
		uint64_t const incomingKey, uint64_t const incomingOutput) const
{
	bool overflow = false;
	uint64_t const base = addSaturating (_accounted, bytes, overflow);
	if (overflow)
		return false;
	return canAdd (batch, base, withWriter, bytes, projectionKnown,
			incomingKey, incomingOutput);
} // SortIterator::incomingFits

uint64_t SortIterator::maxIncoming (Batch const & batch, bool const withWriter) const
{
	if (_accounted > (uint64_t) MEMORY_SIZE)
		return 0;
	uint64_t lo = 0;
	uint64_t hi = (uint64_t) MEMORY_SIZE - _accounted;
	uint64_t best = 0;
	bool any = false;
	while (lo <= hi)
	{
		uint64_t const mid = lo + (hi - lo) / 2;
		if (incomingFits (batch, mid, withWriter))
		{
			best = mid;
			any = true;
			if (mid == hi)
				break;
			lo = mid + 1;
		}
		else
		{
			if (mid == 0)
				break;
			hi = mid - 1;
		}
	}
	if ( ! any)
		return 0;
	return best;
} // SortIterator::maxIncoming

namespace
{

struct Forecast
{
	uint64_t accounted;
	uint64_t minRow;
	uint64_t maxRow;
	uint64_t maxKey;
	uint64_t maxOutput;
	size_t count;
	size_t cap;
	int inputColumns;
	int tsvKind;
	std::vector<int> const * keys;
	bool anyRow;
	bool fits;
	// True when a partial key contributed only the all-heap bound.
	bool boundOnly;
}; // struct Forecast

static bool forecastFits (uint64_t const base, uint64_t const extra)
{
	if (extra > (uint64_t) MEMORY_SIZE  ||  base > (uint64_t) MEMORY_SIZE)
		return false;
	return base <= (uint64_t) MEMORY_SIZE - extra;
} // forecastFits

static bool forecastAccept (RowPreview const & row, void * const arg)
{
	Forecast * const forecast = static_cast <Forecast *> (arg);
	uint64_t const bytes = row.bytes;
	bool overflow = false;
	uint64_t const base = addSaturating (forecast->accounted, bytes, overflow);
	size_t const newCount = forecast->count + 1;
	size_t const newCap = growCap (forecast->cap, newCount);
	uint64_t const overlap = (newCap > forecast->cap)
			? (uint64_t) newCap * (uint64_t) sizeof (Record *) : 0;
	uint64_t const delta = (newCap > forecast->cap)
			? (uint64_t) (newCap - forecast->cap) * (uint64_t) sizeof (Record *) : 0;
	uint64_t const sortExtra = delta + auxiliaryBytes (newCount);
	if (overflow
			||  (overlap != 0  &&  ! forecastFits (base, overlap))
			||  ! forecastFits (base, sortExtra))
	{
		forecast->fits = false;
		return false;
	}
	if (newCap > forecast->cap)
	{
		forecast->accounted += (uint64_t) newCap * (uint64_t) sizeof (Record *);
		if (forecast->cap > 0)
			forecast->accounted -= (uint64_t) forecast->cap * (uint64_t) sizeof (Record *);
		forecast->cap = newCap;
	}
	forecast->accounted += bytes;
	forecast->count = newCount;
	uint64_t key = 0;
	uint64_t output = 0;
	bool exact = false;
	if (forecast->keys != NULL)
		exact = exactFromPreview (* forecast->keys, row, key, output);
	if ( ! exact)
	{
		int kind = row.layoutKnown ? (row.tsv ? 1 : 0) : forecast->tsvKind;
		size_t const keyCount = forecast->keys == NULL ? 0 : forecast->keys->size ();
		upperCountSizes (forecast->inputColumns, keyCount, bytes, kind, key, output);
		// A partial key may be smaller than this bound. A bound that already
		// fits is safe to keep. A bound that misses does not prove the key
		// misses, and it must not be used to drop the writer.
		bool const partial = forecast->inputColumns > 0
				&&  (size_t) forecast->inputColumns > keyCount;
		bool const boundMisses = key > (uint64_t) MEMORY_SIZE
				||  forecast->accounted > (uint64_t) MEMORY_SIZE
				||  (key <= (uint64_t) MEMORY_SIZE
						&&  forecast->accounted > (uint64_t) MEMORY_SIZE - key);
		if (partial  &&  boundMisses)
			forecast->boundOnly = true;
	}
	if ( ! forecast->anyRow  ||  bytes < forecast->minRow)
		forecast->minRow = bytes;
	if ( ! forecast->anyRow  ||  bytes > forecast->maxRow)
		forecast->maxRow = bytes;
	if ( ! forecast->anyRow  ||  key > forecast->maxKey)
		forecast->maxKey = key;
	if ( ! forecast->anyRow  ||  output > forecast->maxOutput)
		forecast->maxOutput = output;
	forecast->anyRow = true;
	return true;
} // forecastAccept

} // namespace

bool SortIterator::unreadFits (Batch const & batch, Iterator * const source)
{
	Forecast forecast;
	forecast.accounted = _accounted;
	forecast.minRow = batch.minRow;
	forecast.maxRow = batch.maxRow;
	forecast.maxKey = batch.maxKey;
	forecast.maxOutput = batch.maxOutput;
	forecast.count = batch.rows.size ();
	forecast.cap = batch.rows.capacity ();
	forecast.inputColumns = _plan->_input->columnCount ();
	forecast.tsvKind = batch.tsvKind;
	forecast.keys = & _plan->_keys;
	forecast.anyRow = batch.any;
	forecast.fits = true;
	forecast.boundOnly = false;
	bool walked = false;
	{
		// Counting line lengths allocates nothing the sort keeps. Phase 0
		// does not adopt those temporaries. The walk is one pass. The
		// committed batch is already summarized and is not scanned again.
		ChildPhase const phase (0);
		walked = source->forEachRemainingSize (forecastAccept, & forecast);
		(void) phase;
	}
	if ( ! walked  ||  ! forecast.fits)
		return false;
	// forecast.accounted is the rows and the final pointer buffer. The
	// auxiliary array was only a side check and is not part of this total.
	// A partial-key bound that misses is not proof the key misses. The
	// records themselves fit, so the caller may drop the writer and measure
	// each key after the row is loaded. A bound that fits is exact enough.
	if (forecast.boundOnly)
		return true;
	return countFinishFits (forecast.accounted, forecast.minRow, forecast.maxKey,
			forecast.maxOutput);
} // SortIterator::unreadFits

bool SortIterator::spillFits (Batch const & batch) const
{
	// sortRows releases its auxiliary array before the directory and the
	// writer exist. The directory string then stays live beside the writer.
	// After noteDirectory charges it, the ledger already holds those bytes.
	uint64_t const aux = auxiliaryBytes (batch.rows.size ());
	uint64_t const reserved = directoryReserve ();
	if (reserved > (uint64_t) MEMORY_SIZE)
		return false;
	uint64_t const writer = writerCost () + reserved;
	if (writer < reserved)
		return false;
	uint64_t const need = aux > writer ? aux : writer;
	return fitsAt (_accounted, need);
} // SortIterator::spillFits

uint64_t SortIterator::directoryReserve () const
{
	if (_dirNoted)
		return 0;
	return plannedDirectoryHeap ();
} // SortIterator::directoryReserve

void SortIterator::commitRow (Batch & batch, Record * const row, uint64_t & seen)
{
	if (batch.rows.empty ())
		batch.order = seen;
	size_t const oldCap = batch.rows.capacity ();
	size_t const need = batch.rows.size () + 1;
	size_t const newCap = growCap (oldCap, need);
	if (newCap > oldCap)
	{
		uint64_t const fresh = (uint64_t) newCap * (uint64_t) sizeof (Record *);
		requireCharge (fresh, kSpillProblem);
		try
		{
			batch.rows.reserve (newCap);
		}
		catch (...)
		{
			releaseAccounted (fresh);
			throw;
		}
		uint64_t actual = (uint64_t) batch.rows.capacity ()
				* (uint64_t) sizeof (Record *);
		if (actual > fresh)
		{
			requireCharge (actual - fresh, kSpillProblem);
		}
		else
			actual = fresh;
		if (oldCap > 0)
			releaseAccounted ((uint64_t) oldCap * (uint64_t) sizeof (Record *));
		batch.pointerBytes = actual;
		++ g_loadPointerReallocs;
	}
	batch.rows.push_back (row);
	uint64_t const bytes = (uint64_t) row->accountedBytes ();
	batch.recordBytes += bytes;
	if (_plan->_mode == COUNT)
	{
		uint64_t key = 0;
		uint64_t output = 0;
		row->countProjection (_plan->_keys, key, output);
		batch.note (bytes, row->isTsv () ? 1 : 0, key, output);
	}
	++ seen;
} // SortIterator::commitRow

void SortIterator::noteDirectory (TempSpace const & temps)
{
	if (_dirNoted)
		return;
	uint64_t const bytes = stringHeapBytes (temps.directory ());
	requireCharge (bytes, kSpillProblem);
	_dirAccounted = bytes;
	_dirNoted = true;
} // SortIterator::noteDirectory

void SortIterator::releasePointerBuffer (Batch & batch)
{
	uint64_t const held = batch.pointerBytes;
	{
		std::vector<Record *> trash;
		batch.rows.swap (trash);
	}
	if (held != 0)
		releaseAccounted (held);
	batch.pointerBytes = 0;
	batch.forgetRows ();
} // SortIterator::releasePointerBuffer

void SortIterator::spillBatch (Batch & batch, TempSpace & temps)
{
	if (batch.rows.empty ())
		return;
	sortRows (batch.rows);
	bool const tsv = batch.rows [0]->isTsv ();
	uint32_t const fixed = tsv ? 0 : (uint32_t) batch.rows [0]->size ();
	uint32_t const columns = (uint32_t) batch.rows [0]->columns ();
	uint64_t const seq = temps.nextSeq ();
	noteDirectory (temps);
	requireCharge (writerCost (), kSpillProblem);
	char path [512];
	formatRun (path, sizeof path, temps.directory (), seq);
	RunWriter * writer = NULL;
	try
	{
		writer = new RunWriter (path, tsv, fixed, columns);
		for (size_t i = 0;  i < batch.rows.size ();  ++ i)
			writer->write (* batch.rows [i]);
		writer->finish ();
		_bytesWritten += writer->bytesWritten ();
		delete writer;
		writer = NULL;
		releaseAccounted (writerCost ());
	}
	catch (...)
	{
		delete writer;
		releaseAccounted (writerCost ());
		throw;
	}

	DiskRun meta;
	meta.seq = seq;
	meta.order = batch.order;
	meta.rows = (uint64_t) batch.rows.size ();
	meta.fixedSize = fixed;
	meta.columns = columns;
	meta.tsv = tsv ? 1u : 0u;
	appendManifest (temps, meta, _bytesWritten);
	++ _initialRuns;

	for (size_t i = 0;  i < batch.rows.size ();  ++ i)
	{
		releaseAccounted ((uint64_t) batch.rows [i]->accountedBytes ());
		delete batch.rows [i];
		batch.rows [i] = NULL;
	}
	batch.rows.clear ();
	batch.forgetRows ();
} // SortIterator::spillBatch

uint64_t SortIterator::fanInFor (uint64_t const maxRecord) const
{
	// One open run allocates a reader object, its page, one record, one
	// cursor slot, one heap slot, and one manifest entry. The writer is a
	// single extra buffer for an intermediate pass. These are the sizes
	// later charged for real allocations, not a stand-in for them.
	uint64_t const per = (uint64_t) sizeof (Cursor) + (uint64_t) sizeof (size_t)
			+ readerCost () + maxRecord + (uint64_t) sizeof (DiskRun);
	// The run being advanced keeps its current record until the replacement
	// has been charged, so one extra record is live during that handoff.
	// DISTINCT keeps one extra row beside the final output. Intermediate
	// passes do not deduplicate, but reserving that row here keeps the
	// final fan-in inside the same budget.
	uint64_t const distinctHold = (_plan->_mode == DISTINCT) ? maxRecord : 0;
	// COUNT builds the output beside the raw row and the open key, releases
	// that key, then allocates the next key. The reserve is those three
	// records: the maxRecord below, plus one key and the output here.
	uint64_t const countHold = (_plan->_mode == COUNT) ? maxRecord + maxRecord + 64 : 0;
	uint64_t const fixed = writerCost () + maxRecord + distinctHold + countHold;
	if (per == 0  ||  _accounted > (uint64_t) MEMORY_SIZE)
		return 0;
	uint64_t const room = (uint64_t) MEMORY_SIZE - _accounted;
	if (room < fixed  ||  (room - fixed) < per)
		return 0;
	return (room - fixed) / per;
} // SortIterator::fanInFor

void SortIterator::mergeGroup (DiskRun const * const group, size_t const count,
		TempSpace & temps, DiskRun & produced)
{
	_countingMerge = true;
	if ((uint64_t) count > _fanIn)
		_fanIn = (uint64_t) count;

	uint64_t cursorCharge = (uint64_t) count * (uint64_t) sizeof (Cursor);
	requireCharge (cursorCharge, kMergeProblem);
	std::vector<Cursor> local;
	std::vector<size_t> heap;
	uint64_t heapCharge = 0;
	bool writerCharged = false;
	RunWriter * writer = NULL;
	try
	{
		local.reserve (count);
		if (local.capacity () > count)
		{
			uint64_t const extra = (uint64_t) (local.capacity () - count)
					* (uint64_t) sizeof (Cursor);
			requireCharge (extra, kMergeProblem);
			cursorCharge += extra;
		}
		local.resize (count);
		for (size_t g = 0;  g < count;  ++ g)
		{
			requireCharge (readerCost (), kMergeProblem);
			char path [512];
			formatRun (path, sizeof path, temps.directory (), group [g].seq);
			try
			{
				local [g].reader = new RunReader (path);
			}
			catch (...)
			{
				releaseAccounted (readerCost ());
				throw;
			}
			local [g].order = group [g].order;
			local [g].row = local [g].reader->next ();
			if (local [g].row != NULL)
			{
				local [g].rowBytes = (uint64_t) local [g].row->accountedBytes ();
				if ( ! charge (local [g].rowBytes))
				{
					delete local [g].row;
					local [g].row = NULL;
					throw PlanError (kMergeProblem);
				}
			}
		}

		heapCharge = (uint64_t) count * (uint64_t) sizeof (size_t);
		requireCharge (heapCharge, kMergeProblem);
		heap.reserve (count);
		if (heap.capacity () > count)
		{
			uint64_t const extra = (uint64_t) (heap.capacity () - count)
					* (uint64_t) sizeof (size_t);
			requireCharge (extra, kMergeProblem);
			heapCharge += extra;
		}
		for (size_t g = 0;  g < count;  ++ g)
		{
			if (local [g].row == NULL)
				continue;
			heap.push_back (g);
			heapSiftUp (heap, heap.size () - 1,
					[&] (size_t const left, size_t const right) -> bool {
				int const cmp = compareRows (* local [left].row, * local [right].row);
				if (cmp != 0)
					return cmp < 0;
				return local [left].order < local [right].order;
			});
		}

		requireCharge (writerCost (), kMergeProblem);
		writerCharged = true;
		uint64_t const seq = temps.nextSeq ();
		char path [512];
		formatRun (path, sizeof path, temps.directory (), seq);
		bool const tsv = group [0].tsv != 0;
		writer = new RunWriter (path, tsv, group [0].fixedSize, group [0].columns);
		uint64_t writtenRows = 0;
		uint64_t order = group [0].order;
		for (size_t g = 1;  g < count;  ++ g)
			if (group [g].order < order)
				order = group [g].order;

		while ( ! heap.empty ())
		{
			size_t const best = heap [0];
			heap [0] = heap.back ();
			heap.pop_back ();
			if ( ! heap.empty ())
				heapSiftDown (heap, 0,
						[&] (size_t const left, size_t const right) -> bool {
					int const cmp = compareRows (* local [left].row, * local [right].row);
					if (cmp != 0)
						return cmp < 0;
					return local [left].order < local [right].order;
				});
			writer->write (* local [best].row);
			++ writtenRows;
			Record * const old = local [best].row;
			uint64_t const oldBytes = local [best].rowBytes;
			Record * incoming = local [best].reader->next ();
			if (incoming != NULL)
			{
				uint64_t const bytes = (uint64_t) incoming->accountedBytes ();
				if ( ! charge (bytes))
				{
					delete incoming;
					throw PlanError (kMergeProblem);
				}
				local [best].row = incoming;
				local [best].rowBytes = bytes;
				heap.push_back (best);
				heapSiftUp (heap, heap.size () - 1,
						[&] (size_t const left, size_t const right) -> bool {
					int const cmp = compareRows (* local [left].row, * local [right].row);
					if (cmp != 0)
						return cmp < 0;
					return local [left].order < local [right].order;
				});
			}
			else
			{
				local [best].row = NULL;
				local [best].rowBytes = 0;
			}
			releaseAccounted (oldBytes);
			delete old;
		}

		writer->finish ();
		_bytesWritten += writer->bytesWritten ();
		delete writer;
		writer = NULL;
		releaseAccounted (writerCost ());
		writerCharged = false;

		for (size_t g = 0;  g < local.size ();  ++ g)
		{
			if (local [g].reader != NULL)
			{
				_bytesRead += local [g].reader->bytesRead ();
				delete local [g].reader;
				local [g].reader = NULL;
				releaseAccounted (readerCost ());
			}
			if (local [g].row != NULL)
			{
				releaseAccounted (local [g].rowBytes);
				delete local [g].row;
				local [g].row = NULL;
			}
		}
		{
			std::vector<size_t> trash;
			heap.swap (trash);
		}
		releaseAccounted (heapCharge);
		heapCharge = 0;
		{
			std::vector<Cursor> trash;
			local.swap (trash);
		}
		releaseAccounted (cursorCharge);
		cursorCharge = 0;

		produced.seq = seq;
		produced.order = order;
		produced.rows = writtenRows;
		produced.fixedSize = group [0].fixedSize;
		produced.columns = group [0].columns;
		produced.tsv = group [0].tsv;
		for (size_t g = 0;  g < count;  ++ g)
		{
			char oldPath [512];
			formatRun (oldPath, sizeof oldPath, temps.directory (), group [g].seq);
			if (unlink (oldPath) != 0)
				throw PlanError ("cannot write run");
		}
	}
	catch (...)
	{
		delete writer;
		if (writerCharged)
			releaseAccounted (writerCost ());
		for (size_t g = 0;  g < local.size ();  ++ g)
		{
			if (local [g].row != NULL)
			{
				releaseAccounted (local [g].rowBytes);
				delete local [g].row;
				local [g].row = NULL;
			}
			if (local [g].reader != NULL)
			{
				_bytesRead += local [g].reader->bytesRead ();
				delete local [g].reader;
				local [g].reader = NULL;
				releaseAccounted (readerCost ());
			}
		}
		if (heapCharge != 0)
		{
			std::vector<size_t> trash;
			heap.swap (trash);
			releaseAccounted (heapCharge);
		}
		if (cursorCharge != 0)
		{
			std::vector<Cursor> trash;
			local.swap (trash);
			releaseAccounted (cursorCharge);
		}
		throw;
	}
} // SortIterator::mergeGroup

void SortIterator::mergeUntil (TempSpace & temps, uint64_t const maxRecord)
{
	uint64_t const limit = fanInFor (maxRecord);
	_fanInLimit = limit;
	uint64_t live = countManifest (temps, _bytesRead);
	if (live >= 2  &&  limit < 2)
		throw PlanError (kMergeProblem);
	if (live <= 1)
	{
		uint64_t const distinctHold = (_plan->_mode == DISTINCT) ? maxRecord : 0;
		uint64_t const countHold = (_plan->_mode == COUNT) ? maxRecord + maxRecord + 64 : 0;
		uint64_t const need = (uint64_t) sizeof (SortExternal) + readerCost ()
				+ maxRecord + maxRecord + distinctHold + countHold + (uint64_t) sizeof (Cursor)
				+ (uint64_t) sizeof (size_t) + (uint64_t) sizeof (DiskRun);
		if (live == 1  &&  ! fitsAt (_accounted, need))
			throw PlanError (kMergeProblem);
	}

	while (limit >= 2  &&  live > limit)
	{
		uint64_t const before = live;
		char manifest [512];
		char tmp [512];
		formatLeaf (manifest, sizeof manifest, temps.directory (), "manifest.bin");
		formatLeaf (tmp, sizeof tmp, temps.directory (), "manifest.tmp");
		bool merged = false;
		uint64_t groupCharge = (uint64_t) limit * (uint64_t) sizeof (DiskRun);
		requireCharge (groupCharge, kMergeProblem);
		try
		{
			std::vector<DiskRun> group;
			group.reserve ((size_t) limit);
			if (group.capacity () > (size_t) limit)
			{
				uint64_t const extra = (uint64_t) (group.capacity () - (size_t) limit)
						* (uint64_t) sizeof (DiskRun);
				requireCharge (extra, kMergeProblem);
				groupCharge += extra;
			}
			ManifestFile in (manifest, false);
			ManifestFile out (tmp, true);
			DiskRun entry;
			while (in.read (entry))
			{
				group.push_back (entry);
				if (group.size () == (size_t) limit)
				{
					DiskRun produced;
					mergeGroup (& group [0], group.size (), temps, produced);
					out.write (produced);
					group.clear ();
					merged = true;
				}
			}
			for (size_t i = 0;  i < group.size ();  ++ i)
				out.write (group [i]);
			_bytesRead += in.bytes ();
			_bytesWritten += out.bytes ();
			out.closeOk ();
			in.closeOk ();
			{
				std::vector<DiskRun> trash;
				group.swap (trash);
			}
			releaseAccounted (groupCharge);
			groupCharge = 0;
		}
		catch (...)
		{
			if (groupCharge != 0)
				releaseAccounted (groupCharge);
			throw;
		}
		if (rename (tmp, manifest) != 0)
			throw PlanError ("cannot write run");
		if (merged)
			++ _mergeRounds;
		live = countManifest (temps, _bytesRead);
		if (live >= before)
			throw PlanError ("cannot write run");
	}
	streamRuns (temps, maxRecord);
} // SortIterator::mergeUntil

void SortIterator::streamRuns (TempSpace & temps, uint64_t const maxRecord)
{
	uint64_t const n = countManifest (temps, _bytesRead);
	uint64_t runCharge = (uint64_t) n * (uint64_t) sizeof (DiskRun);
	if (n > 0)
		requireCharge (runCharge, kMergeProblem);
	std::vector<DiskRun> runs;
	try
	{
		if (n > 0)
		{
			runs.reserve ((size_t) n);
			if (runs.capacity () > (size_t) n)
			{
				uint64_t const extra = (uint64_t) (runs.capacity () - (size_t) n)
						* (uint64_t) sizeof (DiskRun);
				requireCharge (extra, kMergeProblem);
				runCharge += extra;
			}
			char manifest [512];
			formatLeaf (manifest, sizeof manifest, temps.directory (), "manifest.bin");
			ManifestFile in (manifest, false);
			DiskRun entry;
			while (in.read (entry))
				runs.push_back (entry);
			_bytesRead += in.bytes ();
			in.closeOk ();
			if (runs.size () != (size_t) n)
				throw PlanError ("truncated run");
		}
	}
	catch (...)
	{
		if (runCharge != 0)
			releaseAccounted (runCharge);
		throw;
	}

	if ((uint64_t) runs.size () > _fanIn)
		_fanIn = (uint64_t) runs.size ();
	if (runs.size () >= 2)
	{
		_countingMerge = true;
		++ _mergeRounds;
	}

	requireCharge ((uint64_t) sizeof (SortExternal), kMergeProblem);
	try
	{
		_external = new SortExternal ();
	}
	catch (...)
	{
		releaseAccounted ((uint64_t) sizeof (SortExternal));
		throw;
	}
	_external->temps.steal (temps);

	try
	{
		if ( ! runs.empty ())
		{
			uint64_t const cursorCharge = (uint64_t) runs.capacity ()
					* (uint64_t) sizeof (Cursor);
			// Reserve first so the charged size is the buffer that exists.
			_external->cursors.reserve (runs.size ());
			requireCharge ((uint64_t) _external->cursors.capacity ()
					* (uint64_t) sizeof (Cursor), kMergeProblem);
			_external->cursors.resize (runs.size ());
			_external->heap.reserve (runs.size ());
			requireCharge ((uint64_t) _external->heap.capacity ()
					* (uint64_t) sizeof (size_t), kMergeProblem);
			(void) cursorCharge;

			for (size_t i = 0;  i < runs.size ();  ++ i)
			{
				requireCharge (readerCost (), kMergeProblem);
				char path [512];
				formatRun (path, sizeof path, _external->temps.directory (), runs [i].seq);
				try
				{
					_external->cursors [i].reader = new RunReader (path);
				}
				catch (...)
				{
					releaseAccounted (readerCost ());
					throw;
				}
				_external->cursors [i].order = runs [i].order;
				_external->cursors [i].row = _external->cursors [i].reader->next ();
				if (_external->cursors [i].row != NULL)
				{
					_external->cursors [i].rowBytes =
							(uint64_t) _external->cursors [i].row->accountedBytes ();
					if ( ! charge (_external->cursors [i].rowBytes))
					{
						delete _external->cursors [i].row;
						_external->cursors [i].row = NULL;
						throw PlanError (kMergeProblem);
					}
					_external->heap.push_back (i);
					heapSiftUp (_external->heap, _external->heap.size () - 1,
							[&] (size_t const left, size_t const right) -> bool {
						int const cmp = compareRows (* _external->cursors [left].row,
								* _external->cursors [right].row);
						if (cmp != 0)
							return cmp < 0;
						return _external->cursors [left].order
								< _external->cursors [right].order;
					});
				}
			}
		}
		{
			std::vector<DiskRun> trash;
			runs.swap (trash);
		}
		if (runCharge != 0)
			releaseAccounted (runCharge);
		runCharge = 0;
		(void) maxRecord;
	}
	catch (...)
	{
		if (runCharge != 0)
			releaseAccounted (runCharge);
		throw;
	}
} // SortIterator::streamRuns

void SortIterator::build ()
{
	Record::resetAccountedCalls ();
	IteratorOwner input (_plan->_input->init ());
	Batch batch;
	TempSpace temps;
	uint64_t maxRecord = 0;
	uint64_t seen = 0;
	uint64_t manifestRuns = 0;
	bool spillable = true;
	Record * pending = NULL;
	bool pendingCharged = false;

	struct SummaryHold
	{
		WitnessRun * run;
		SummaryHold () : run (NULL) {}
		~SummaryHold () { delete run; }
		WitnessRun * release ()
		{
			WitnessRun * const held = run;
			run = NULL;
			return held;
		}
	} summary;

	try
	{
		for (;;)
		{
			if (pending == NULL)
			{
				// Decide from the next row's own size. The largest row seen
				// so far is not a bound. Eof leaves the resident batch in
				// memory. Unknown is only for a source that cannot say, and
				// that path still spills a non-empty batch before reading.
				bool const withWriter = spillable;
				uint64_t const room = maxIncoming (batch, withWriter);
				InputPeek peek;
				{
					ChildPhase const peekPhase (0);
					peek = input.get ()->peekNext (room);
					(void) peekPhase;
				}
				// Eof still has to be read. A witness marks its run complete only
				// from next() returning NULL, and the sort keeps that summary.
				bool const known = peek.kind == InputPeekKnown;
				bool peekProjected = false;
				uint64_t peekKey = 0;
				uint64_t peekOutput = 0;
				if (known)
					peekProjected = exactFromPeek (_plan->_keys, peek, peekKey, peekOutput);
				// Column heaps may be absent. Build the row inside the source,
				// which still owns it, and read the real key before this sort
				// charges the record or reserves a writer beside it.
				if (known  &&  ! peekProjected  &&  _plan->_mode == COUNT
						&&  peek.bytes <= (uint64_t) MEMORY_SIZE
						&&  ! _plan->_keys.empty ())
				{
					ChildPhase const refinePhase (0);
					uint64_t refinedKey = 0;
					uint64_t refinedOutput = 0;
					bool const refined = input.get ()->measureCountProjection (
							& _plan->_keys [0], (int) _plan->_keys.size (),
							refinedKey, refinedOutput);
					(void) refinePhase;
					if (refined)
					{
						peekProjected = true;
						peekKey = refinedKey;
						peekOutput = refinedOutput;
					}
				}
				if (peek.kind == InputPeekUnknown)
				{
					if ( ! batch.rows.empty ()  &&  spillable)
					{
						if (spillFits (batch))
						{
							spillBatch (batch, temps);
							++ manifestRuns;
							continue;
						}
						if (manifestRuns == 0)
						{
							spillable = false;
							continue;
						}
						throw PlanError (kSpillProblem);
					}
				}
				else if (peek.kind != InputPeekEof
						&&  ( ! known  ||  ! incomingFits (batch, peek.bytes, withWriter,
								peekProjected, peekKey, peekOutput)))
				{
					bool const noRuns = manifestRuns == 0;
					uint64_t const memRoom = maxIncoming (batch, false);
					bool const memFits = known
							&&  incomingFits (batch, peek.bytes, false,
									peekProjected, peekKey, peekOutput);
					bool const retryWider = peek.kind == InputPeekNeedRoom
							&&  memRoom > room;
					if (batch.rows.empty ())
					{
						// An empty batch cannot be spilled. Drop the writer
						// only when the whole unread input fits without it.
						if (spillable  &&  noRuns  &&  memFits
								&&  unreadFits (batch, input.get ()))
						{
							spillable = false;
							continue;
						}
						if (spillable  &&  noRuns  &&  retryWider)
						{
							spillable = false;
							continue;
						}
						if (known)
						{
							uint64_t const alone = peek.bytes
									+ (uint64_t) sizeof (Record *);
							if (peek.bytes > (uint64_t) MEMORY_SIZE
									||  alone > (uint64_t) MEMORY_SIZE)
								throw PlanError (kRecordProblem);
							throw PlanError (kSpillProblem);
						}
						throw PlanError (kRecordProblem);
					}
					// NeedRoom only means the size was not learned yet.
					// Ask again with the in-memory room before writing a run.
					if (spillable  &&  noRuns  &&  retryWider)
					{
						spillable = false;
						continue;
					}
					// The next row does not fit with the current reservation.
					// That is the writer, or a COUNT batch the sort can hold
					// but cannot aggregate. Keep the batch in memory when
					// nothing has been spilled and every unread row still
					// fits without the writer, including that aggregation.
					// Crossing that line is otherwise too late: once the
					// batch itself cannot be written, a later row that does
					// not fit has nowhere to go. Spill first while the writer
					// still fits, including the directory path on the first
					// spill.
					if (spillable  &&  noRuns  &&  memFits
							&&  unreadFits (batch, input.get ()))
					{
						spillable = false;
						continue;
					}
					if (spillFits (batch))
					{
						spillBatch (batch, temps);
						++ manifestRuns;
						spillable = true;
						continue;
					}
					// spillable == false is not a failure by itself. The row
					// may still fit, or the batch may still be writable.
					if (noRuns  &&  memFits)
					{
						spillable = false;
						continue;
					}
					throw PlanError (kSpillProblem);
				}

				{
					ChildPhase const nextPhase (2);
					pending = input.get ()->next ();
					(void) nextPhase;
				}
				if (pending == NULL)
					break;
				uint64_t const rec = (uint64_t) pending->accountedBytes ();
				bool recordProjected = false;
				uint64_t recordKey = 0;
				uint64_t recordOutput = 0;
				if (_plan->_mode == COUNT)
				{
					pending->countProjection (_plan->_keys, recordKey, recordOutput);
					recordProjected = true;
				}
				if (known  &&  rec > peek.bytes
						&&  ! incomingFits (batch, rec, spillable,
								recordProjected, recordKey, recordOutput))
				{
					delete pending;
					pending = NULL;
					uint64_t const alone = rec + (uint64_t) sizeof (Record *);
					if (alone > (uint64_t) MEMORY_SIZE)
						throw PlanError (kRecordProblem);
					throw PlanError (kSpillProblem);
				}
				if ( ! charge (rec))
				{
					delete pending;
					pending = NULL;
					// The row is already allocated. It does not fit on top of
					// what this sort is holding. That is the single-record
					// error only when the row would not fit by itself.
					uint64_t const alone = rec + (uint64_t) sizeof (Record *);
					if (alone > (uint64_t) MEMORY_SIZE)
						throw PlanError (kRecordProblem);
					throw PlanError (kSpillProblem);
				}
				pendingCharged = true;
				if (rec > maxRecord)
					maxRecord = rec;
			}

			if (batch.rows.empty ())
			{
				uint64_t const pendingBytes = (uint64_t) pending->accountedBytes ();
				bool recordProjected = false;
				uint64_t recordKey = 0;
				uint64_t recordOutput = 0;
				if (_plan->_mode == COUNT)
				{
					pending->countProjection (_plan->_keys, recordKey, recordOutput);
					recordProjected = true;
				}
				if (canAdd (batch, _accounted, true, pendingBytes,
						recordProjected, recordKey, recordOutput))
				{
					commitRow (batch, pending, seen);
					pending = NULL;
					pendingCharged = false;
					spillable = true;
					continue;
				}
				if (manifestRuns == 0  &&  canAdd (batch, _accounted, false, pendingBytes,
						recordProjected, recordKey, recordOutput))
				{
					commitRow (batch, pending, seen);
					pending = NULL;
					pendingCharged = false;
					spillable = false;
					continue;
				}
				uint64_t const alone = (uint64_t) pending->accountedBytes ()
						+ (uint64_t) sizeof (Record *);
				releaseAccounted ((uint64_t) pending->accountedBytes ());
				delete pending;
				pending = NULL;
				pendingCharged = false;
				if (alone > (uint64_t) MEMORY_SIZE)
					throw PlanError (kRecordProblem);
				throw PlanError (kSpillProblem);
			}

			uint64_t const pendingBytes = (uint64_t) pending->accountedBytes ();
			bool recordProjected = false;
			uint64_t recordKey = 0;
			uint64_t recordOutput = 0;
			if (_plan->_mode == COUNT)
			{
				pending->countProjection (_plan->_keys, recordKey, recordOutput);
				recordProjected = true;
			}
			if (spillable  &&  canAdd (batch, _accounted, true, pendingBytes,
					recordProjected, recordKey, recordOutput))
			{
				commitRow (batch, pending, seen);
				pending = NULL;
				pendingCharged = false;
				continue;
			}
			if (spillable  &&  spillFits (batch))
			{
				spillBatch (batch, temps);
				++ manifestRuns;
				continue;
			}
			if ( ! spillable  &&  canAdd (batch, _accounted, false, pendingBytes,
					recordProjected, recordKey, recordOutput))
			{
				commitRow (batch, pending, seen);
				pending = NULL;
				pendingCharged = false;
				continue;
			}
			// This row is still owned and charged. A writer has to fit beside
			// it. Dropping the charge while the record is alive hides the
			// bytes from the ledger.
			if ( ! batch.rows.empty ()  &&  spillFits (batch))
			{
				spillBatch (batch, temps);
				++ manifestRuns;
				spillable = true;
				continue;
			}
			releaseAccounted ((uint64_t) pending->accountedBytes ());
			delete pending;
			pending = NULL;
			pendingCharged = false;
			throw PlanError (kSpillProblem);
		}
	}
	catch (...)
	{
		if (pendingCharged  &&  pending != NULL)
			releaseAccounted ((uint64_t) pending->accountedBytes ());
		delete pending;
		pending = NULL;
		if (_dirAccounted != 0)
			releaseAccounted (_dirAccounted);
		_dirAccounted = 0;
		throw;
	}

	WitnessIterator * const witness =
			dynamic_cast <WitnessIterator *> (input.get ());
	if (witness != NULL)
		summary.run = witness->releaseRun ();
	Iterator * const child = input.get ();
	input.release ();
	delete child;

	if (manifestRuns == 0  &&  _plan->_mode == COUNT  &&  ! batch.rows.empty ())
	{
		// The load loop refuses a row that would make this aggregation
		// impossible. This is the same test for a batch that is already
		// resident at end of input: spill it if it cannot be finished,
		// instead of sorting it and failing inside the reducer.
		if ( ! countFinishFits (_accounted, batch.minRow, batch.maxKey,
				batch.maxOutput))
		{
			if ( ! spillFits (batch))
				throw PlanError (kSpillProblem);
			spillBatch (batch, temps);
			++ manifestRuns;
		}
	}

	if (manifestRuns == 0)
	{
		if (batch.rows.size () >= 2)
			sortRows (batch.rows);
		_rows.swap (batch.rows);
		batch.pointerBytes = 0;
		batch.recordBytes = 0;
		_consumed = (RowCount) _rows.size ();
		if (_plan->_mode != DISTINCT  &&  _plan->_mode != COUNT)
			_output = _consumed;
		applyDefect ();
		_inputSummary = summary.release ();
		traceprintf ("in-memory sort consumed %lu rows; peak accounted %lu of %lu\n",
				(unsigned long) _consumed,
				(unsigned long) _peakAccounted,
				(unsigned long) MEMORY_SIZE);
		_loadAccountedCalls = Record::accountedCallCount ();
		return;
	}

	if ( ! batch.rows.empty ())
	{
		if ( ! spillFits (batch))
			throw PlanError (kSpillProblem);
		spillBatch (batch, temps);
		++ manifestRuns;
	}
	releasePointerBuffer (batch);
	mergeUntil (temps, maxRecord);
	_consumed = (RowCount) seen;
	if (_plan->_mode != DISTINCT  &&  _plan->_mode != COUNT)
		_output = _consumed;
	_inputSummary = summary.release ();
	if (_plan->_defect != SortOk  &&  _external != NULL
			&&  _plan->_mode == PLAIN)
		materializeDefect ();
	traceprintf ("external sort runs=%lu rounds=%lu fan_in=%lu peak=%lu budget=%lu\n",
			(unsigned long) _initialRuns,
			(unsigned long) _mergeRounds,
			(unsigned long) _fanIn,
			(unsigned long) _peakAccounted,
			(unsigned long) MEMORY_SIZE);
	_loadAccountedCalls = Record::accountedCallCount ();
	(void) manifestRuns;
} // SortIterator::build
