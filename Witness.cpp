#include <new>
#include <string.h>

#include "Witness.h"

// When non-zero, the witness constructor throws while copying sort keys,
// after the child iterator exists and before this object is constructed.
extern "C" int cs764_witness_key_fail = 0;

// Defined in Sort.cpp. Null unless an allocation test is running.
// Phase 3 is this witness's saved row. It is not the record handed to Sort.
extern "C" void (* cs764_alloc_phase_hook) (int);

static void witnessAllocPhase (int const phase)
{
	if (cs764_alloc_phase_hook != NULL)
		cs764_alloc_phase_hook (phase);
} // witnessAllocPhase
#include "Sort.h"

void witnessAccumulate (uint64_t & sum1, uint64_t & sum2,
		uint64_t const hash1, uint64_t const hash2)
{
	sum1 = (sum1 * 0x100000001b3ull) ^ hash1;
	sum2 = (sum2 * 0xC6A4A7935BD1E995ull) ^ hash2;
} // witnessAccumulate

void witnessMixRow (Record const & row, uint64_t & sum1, uint64_t & sum2)
{
	uint64_t hash1 = 0;
	uint64_t hash2 = 0;
	row.fingerprint (hash1, hash2);
	// Addition is commutative, so a multiset matches in scan order or in
	// sorted order. An off-by-one can still cancel across two rows; COUNT
	// output uses witnessAccumulate instead.
	sum1 += hash1;
	sum2 += hash2;
} // witnessMixRow

WitnessPlan::WitnessPlan (Plan * const input)
	: _input (input), _epoch (0), _sortVerified (false)
{
	TRACE (false);
} // WitnessPlan::WitnessPlan

WitnessPlan::~WitnessPlan ()
{
	TRACE (false);
	delete _input;
} // WitnessPlan::~WitnessPlan

int WitnessPlan::columnCount () const
{
	return _input->columnCount ();
} // WitnessPlan::columnCount

Iterator * WitnessPlan::init () const
{
	TRACE (false);
	// A new execution starts unverified. This does not clear any iterator's
	// own WitnessRun; each iterator owns the summary the sort captured.
	++ _epoch;
	_sortVerified = false;
	return new WitnessIterator (this, _epoch);
} // WitnessPlan::init

namespace
{

// Owns the child until the constructor finishes. init () throwing never
// creates this object, so an uninitialized child is not deleted here.
class IteratorOwner
{
public:
	explicit IteratorOwner (Iterator * const iterator) : _iterator (iterator) {}
	~IteratorOwner () { delete _iterator; }
	Iterator * get () const { return _iterator; }
	Iterator * release ()
	{
		Iterator * const iterator = _iterator;
		_iterator = NULL;
		return iterator;
	}
private:
	Iterator * _iterator;
	IteratorOwner (IteratorOwner const &);
	IteratorOwner & operator = (IteratorOwner const &);
};

} // namespace

// A child/outer Witness control object is not the consuming operator's
// dynamic working state. Exclude its actual allocation by identity.
void *WitnessIterator::operator new(size_t bytes)
{
    witnessAllocPhase(4);
    try { void *p=::operator new(bytes); witnessAllocPhase(0); return p; }
    catch(...) { witnessAllocPhase(0); throw; }
}
void WitnessIterator::operator delete(void *p) noexcept { ::operator delete(p); }

WitnessIterator::WitnessIterator (WitnessPlan const * const plan, int const epoch)
	: _plan (plan), _epoch (epoch), _input (NULL),
	  _fold1 (0), _fold2 (0),
	  _inputRun (NULL), _join (NULL), _filter (NULL), _checking (false), _distinct (false),
	  _aggregate (false), _wholeRecord (false),
	  _previous (NULL), _verified (false), _failed (false)
{
	// Child init () is the constructor argument. If it throws, this guard is
	// never created and _input is still null, so nothing deletes it twice.
	IteratorOwner child (plan->_input->init ());
	TRACE (false);

	// A join is not a sort. This has to run before the sort early-return.
	// EOF alone does not verify it, and its output is not the input multiset.
	_join = dynamic_cast <JoinCheck const *> (child.get ());
	if (_join != NULL)
		_checking = true;

	// A filter is not a sort and not a join. Its rows stay in input order.
	_filter = dynamic_cast <FilterCheck const *> (child.get ());
	if (_filter != NULL)
		_checking = true;

	WitnessedOperator const * const op =
			dynamic_cast <WitnessedOperator const *> (plan->_input);
	if (op == NULL  ||  ! op->checksSortedOutput ())
	{
		_input = child.release ();
		return;
	}

	_checking = true;
	_distinct = op->removesDuplicates ();
	_aggregate = op->aggregates ();
	_wholeRecord = op->sortsWholeRecord ();
	// sortedKeys () copies a vector and can throw. The guard still owns the
	// child; this object's destructor will not run.
	if (cs764_witness_key_fail != 0)
		throw std::bad_alloc ();
	witnessAllocPhase(3);
    _keys = op->sortedKeys ();
    witnessAllocPhase(1);
	// A sort has already drained its input witness. InStream fills the
	// pointer only when its own input reaches EOF, so verify () reads it again.
	DistinctCheck const * const check = dynamic_cast <DistinctCheck const *> (child.get ());
	if (check != NULL)
		_inputRun = check->inputSummary ();
	_input = child.release ();
} // WitnessIterator::WitnessIterator

WitnessIterator::~WitnessIterator ()
{
	TRACE (false);
	delete _previous;
	_previous = NULL;
	delete _input;
} // WitnessIterator::~WitnessIterator

WitnessRun * WitnessIterator::releaseRun ()
{
	return new WitnessRun (_run);
} // WitnessIterator::releaseRun

void WitnessIterator::addEmitted (Record const & row)
{
	witnessMixRow (row, _run.sum1, _run.sum2);
	if (_aggregate  ||  _filter != NULL)
	{
		uint64_t hash1 = 0;
		uint64_t hash2 = 0;
		row.fingerprint (hash1, hash2);
		witnessAccumulate (_fold1, _fold2, hash1, hash2);
	}
	if (_join != NULL)
	{
		if (_join->joinChecksSet ())
		{
			// Same full-row fingerprint from either input. A side tag would
			// make a left copy and a right copy look like different elements.
			uint64_t hash1 = 0;
			uint64_t hash2 = 0;
			row.fingerprint (hash1, hash2);
			_fold1 += hash1;
			_fold2 += hash2;
		}
		else if (_join->joinOutputSide () == 0)
		{
			int const leftCols = _join->joinLeftColumns ();
			int const rightCols = row.columns () - leftCols;
			uint64_t left1 = 0;
			uint64_t left2 = 0;
			uint64_t right1 = 0;
			uint64_t right2 = 0;
			// 'L' and 'R' are mixed into the hash. The product of the two
			// sides is then not the same product with the halves swapped.
			row.fingerprintRange (0, leftCols, left1, left2, 'L');
			row.fingerprintRange (leftCols, rightCols, right1, right2, 'R');
			// Sum of per-pair products. For one key this equals
			// (sum of left hashes) * (sum of right hashes).
			_fold1 += left1 * right1;
			_fold2 += left2 * right2;
		}
		else
		{
			// One preserved side. The tag is the side the join claims to
			// emit, so the other side's rows fail even at the same width.
			int const shape = _join->joinOutputSide ();
			unsigned char const tag = shape == 1 ? 'L' : 'R';
			uint64_t hash1 = 0;
			uint64_t hash2 = 0;
			row.fingerprintRange (0, row.columns (), hash1, hash2, tag);
			_fold1 += hash1;
			_fold2 += hash2;
		}
	}
	++ _run.count;
} // WitnessIterator::addEmitted

static bool runsMatch (WitnessRun const * const left, WitnessRun const * const right)
{
	return left != NULL  &&  right != NULL
			&&  left->count == right->count
			&&  left->sum1 == right->sum1
			&&  left->sum2 == right->sum2;
} // runsMatch

void WitnessIterator::verify ()
{
	if (_verified)
		return;
	if (_failed)
		throw PlanError ("witness: sort check failed");
	DistinctCheck const * const check = dynamic_cast <DistinctCheck const *> (_input);
	WitnessRun const * const inputRun = (check != NULL) ? check->inputSummary () : _inputRun;
	if (_distinct)
	{
		// The ordered stream, duplicates included, still has to be the input
		// multiset. The unique summary was counted from that same stream.
		WitnessRun const * const sorted = (check != NULL) ? check->sortedSummary () : NULL;
		WitnessRun const * const expected = (check != NULL) ? check->distinctSummary () : NULL;
		if (inputRun == NULL  ||  ! inputRun->complete  ||  inputRun->failed
				||  sorted == NULL  ||  ! sorted->complete  ||  sorted->failed)
			throw PlanError ("witness: input summary is incomplete");
		if (inputRun->count != sorted->count)
			throw PlanError ("witness: row count changed");
		if (inputRun->sum1 != sorted->sum1  ||  inputRun->sum2 != sorted->sum2)
			throw PlanError ("witness: row contents changed");
		if (expected == NULL  ||  ! expected->complete  ||  expected->failed)
			throw PlanError ("witness: distinct summary is incomplete");
		if (expected->count != _run.count)
			throw PlanError ("witness: distinct row count changed");
		if (expected->sum1 != _run.sum1  ||  expected->sum2 != _run.sum2)
			throw PlanError ("witness: distinct contents changed");
	}
	else if (_aggregate)
	{
		// The raw ordered stream still matches the input. The expected groups
		// were sealed by the operator's observer, not copied from this output.
		WitnessRun const * const sorted = (check != NULL) ? check->sortedSummary () : NULL;
		WitnessRun const * const expected = (check != NULL) ? check->aggregateSummary () : NULL;
		if (inputRun == NULL  ||  ! inputRun->complete  ||  inputRun->failed
				||  sorted == NULL  ||  ! sorted->complete  ||  sorted->failed)
			throw PlanError ("witness: input summary is incomplete");
		if (inputRun->count != sorted->count)
			throw PlanError ("witness: row count changed");
		if (inputRun->sum1 != sorted->sum1  ||  inputRun->sum2 != sorted->sum2)
			throw PlanError ("witness: row contents changed");
		if (expected == NULL  ||  ! expected->complete  ||  expected->failed)
			throw PlanError ("witness: aggregate summary is incomplete");
		if (expected->count != _run.count)
			throw PlanError ("witness: aggregate row count changed");
		if (expected->sum1 != _fold1  ||  expected->sum2 != _fold2)
			throw PlanError ("witness: aggregate contents changed");
	}
	else if (_join != NULL)
	{
		// Pair fingerprints, not the sort multiset. The expected side was
		// sealed from the two inputs. This side folded the emitted rows.
		WitnessRun const * const expected = _join->expectedPairs ();
		if (expected == NULL  ||  ! expected->complete  ||  expected->failed)
			throw PlanError ("witness: join summary is incomplete");
		if (expected->count != _run.count)
			throw PlanError ("witness: join row count changed");
		if (expected->sum1 != _fold1  ||  expected->sum2 != _fold2)
			throw PlanError ("witness: join contents changed");
	}
	else if (_filter != NULL)
	{
		// Order-sensitive fold of the rows that should have passed. This is
		// not the sort multiset and not a join product. A missing or unfinished
		// observer summary is not treated as a match.
		WitnessRun const * const raw = _filter->rawSummary ();
		WitnessRun const * const expected = _filter->expectedPass ();
		if (raw == NULL  ||  expected == NULL
				||  ! raw->complete  ||  raw->failed
				||  ! expected->complete  ||  expected->failed)
			throw PlanError ("witness: filter summary is incomplete");
		if (expected->count != _run.count)
			throw PlanError ("witness: filter output count changed");
		if (expected->sum1 != _fold1  ||  expected->sum2 != _fold2)
			throw PlanError ("witness: filter output summary changed");
	}
	else
	{
		// Incomplete covers a nested witness that threw before EOF, and a sort
		// whose input was not a witness at all.
		if (inputRun == NULL  ||  ! inputRun->complete  ||  inputRun->failed)
			throw PlanError ("witness: input summary is incomplete");
		if ( ! runsMatch (inputRun, & _run))
		{
			if (inputRun->count != _run.count)
				throw PlanError ("witness: row count changed");
			throw PlanError ("witness: row contents changed");
		}
	}

	_verified = true;
	// Only the newest init of this plan. An older iterator must not mark
	// a newer one that has not finished.
	if (_epoch == _plan->_epoch)
		_plan->_sortVerified = true;
} // WitnessIterator::verify

Record * WitnessIterator::next ()
{
	TRACE (false);

	if (_failed)
		throw PlanError ("witness: sort check failed");

    Record *row=NULL;
    try { row=_input->next(); }
    catch(...) { _failed=true; _verified=false; _run.failed=true; _run.complete=false; throw; }
	if (row == NULL)
	{
		delete _previous;
		_previous = NULL;
		// next () at EOF is the verification point. commit () is not required.
		// A witness that checks a sort still publishes every row it emitted,
		// so the same object can be the input summary of a sort above it.
		if ( ! _checking)
		{
			_run.complete = true;
			return NULL;
		}
		try
		{
			verify ();
			_run.complete = true;
		}
		catch (...)
		{
			_failed = true;
			_run.failed = true;
			_run.complete = false;
			throw;
		}
		return NULL;
	}

	try
	{
		bool const setOutput = _join != NULL  &&  _join->joinChecksSet ();
		// Filter output is not checked for ascending keys.
		if (_checking  &&  _filter == NULL  &&  _join == NULL  &&  _previous != NULL)
		{
			std::vector<int> const * const keys = _wholeRecord ? NULL : & _keys;
			// compareKeys does not touch SortIterator's counters.
			int const cmp = _previous->compareKeys (* row, keys, NULL);
			if (cmp > 0)
				throw PlanError ("witness: rows out of order");
			if (_distinct  &&  cmp == 0)
				throw PlanError ("witness: duplicate row");
			if (_aggregate  &&  cmp == 0)
				throw PlanError ("witness: duplicate group");
		}
		if (setOutput  &&  _previous != NULL)
		{
			// Full-row order, NULL equal to NULL. This is not a sort counter.
			int const cmp = _previous->compare (* row);
			if (cmp > 0)
				throw PlanError ("witness: rows out of order");
			if (cmp == 0)
				throw PlanError ("witness: duplicate row");
		}
		addEmitted (* row);
		if (_checking  &&  _filter == NULL  &&  (_join == NULL  ||  setOutput))
		{
			// The clone outlives this call. Keep it out of the sort's phase
			// so a later adopt does not treat it as the pending record.
			witnessAllocPhase (3);
			Record * kept = NULL;
			try
			{
				kept = row->clone ();
			}
			catch (...)
			{
				witnessAllocPhase (1);
				throw;
			}
			witnessAllocPhase (1);
			delete _previous;
			_previous = kept;
		}
	}
	catch (...)
	{
		_failed = true;
		_run.failed = true;
		_run.complete = false;
		delete row;
		throw;
	}
	return row;
} // WitnessIterator::next

InputPeek WitnessIterator::peekNext (uint64_t const room)
{
	return _input->peekNext (room);
} // WitnessIterator::peekNext

bool WitnessIterator::measureCountProjection (int const * const keys, int const keyCount,
		uint64_t & keyBytes, uint64_t & outputBytes)
{
	return _input->measureCountProjection (keys, keyCount, keyBytes, outputBytes);
} // WitnessIterator::measureCountProjection

bool WitnessIterator::forEachRemainingSize (bool (* accept) (RowPreview const & row, void * arg),
		void * arg)
{
	return _input->forEachRemainingSize (accept, arg);
} // WitnessIterator::forEachRemainingSize
