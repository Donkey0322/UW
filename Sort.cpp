#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#include "Sort.h"
#include "MemHierarchy.h"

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

class RecordList
{
public:
	~RecordList () { clear (); }
	void clear ()
	{
		for (size_t i = 0;  i < rows.size ();  ++ i)
		{
			delete rows [i];
			rows [i] = NULL;
		}
		rows.clear ();
	}
	void push (Record * const row)
	{
		// push_back of a pointer is amortized O(1). If the buffer allocation
		// fails, the pointer is not inserted and this list does not own row.
		// The caller deletes that record. A per-element reserve is not required
		// and would copy the existing pointers on every append.
		size_t const before = rows.capacity ();
		rows.push_back (row);
		if (rows.capacity () != before)
			++ g_loadPointerReallocs;
	}
	std::vector<Record *> rows;
}; // class RecordList

} // namespace

SortPlan::SortPlan (Plan * const input)
	: _input (input), _keys (), _mode (PLAIN), _counted (ALL_ROWS),
	  _legacy (true), _defect (SortOk),
	  _finishedComparisons (0), _finishedFieldComparisons (0)
{
	TRACE (false);
} // SortPlan::SortPlan

SortPlan::SortPlan (Plan * const input, std::vector<int> const & keys,
		SortMode const mode, int const counted)
try
	: _input (input), _keys (keys), _mode (mode), _counted (counted),
	  _legacy (false), _defect (SortOk),
	  _finishedComparisons (0), _finishedFieldComparisons (0)
{
	TRACE (false);
	if (_mode != PLAIN)
	{
		char message [160];
		snprintf (message, sizeof message, "SortPlan mode %d counted %d is not implemented",
				(int) _mode, _counted);
		throw PlanError (message);
	}
	if (_keys.empty ())
		throw PlanError ("sort requires at least one key");

	int const columns = _input->columnCount ();
	for (size_t i = 0;  i < _keys.size ();  ++ i)
	{
		if (_keys [i] < 0  ||  (columns >= 0  &&  _keys [i] >= columns))
			throw PlanError ("invalid sort key");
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
	return _input->columnCount ();
} // SortPlan::columnCount

SortIterator::SortIterator (SortPlan const * const plan) :
	_plan (plan),
	_consumed (0), _produced (0), _output (0),
	_comparisons (0), _fieldComparisons (0),
	_inputSummary (NULL)
{
	TRACE (false);

	// The child iterator is drained here and then destroyed. It is not kept
	// as a member: a member would dangle after delete and could be used by
	// mistake from next () or the destructor. IteratorOwner and RecordList
	// release both if next () throws before this constructor finishes.
	IteratorOwner input (_plan->_input->init ());
	RecordList got;

	// MEMORY_SIZE counts record payloads only (Record::size ()). It does not
	// count Record objects, allocator overhead, this pointer vector, or the
	// merge auxiliary array allocated in sortRows ().
	uint64_t bytes = 0;
	for (;;)
	{
		Record * const row = input.get ()->next ();
		if (row == NULL)
			break;
		try
		{
			bytes += row->size ();
			if (bytes > MEMORY_SIZE)
			{
				fprintf (stderr,
						"error: in-memory sort payload %lu bytes exceeds MEMORY_SIZE %lu "
						"after reading %lu records. This check counts record payloads only, "
						"not Record objects, vectors, or the merge auxiliary pointer array.\n",
						(unsigned long) bytes,
						(unsigned long) MEMORY_SIZE,
						(unsigned long) (got.rows.size () + 1));
				delete row;
				got.clear ();
				Iterator * const child = input.get ();
				input.release ();
				delete child;
				exit (1);  // exit skips destructors; resources above are already freed
			}
			got.push (row);
		}
		catch (...)
		{
			delete row;
			throw;
		}
	}

	// Copy the input witness's run before deleting that iterator. The copy is
	// this execution's summary; another init of the same plan has its own.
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
	WitnessIterator * const witness =
			dynamic_cast <WitnessIterator *> (input.get ());
	if (witness != NULL)
		summary.run = witness->releaseRun ();

	Iterator * const child = input.get ();
	input.release ();
	delete child;

	_rows.swap (got.rows);
	try
	{
		sortRows ();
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
	_consumed = (RowCount) _rows.size ();
	_output = _consumed;
	applyDefect ();

	size_t const n = _rows.size ();
	size_t const auxBytes = (n < 2) ? 0 : n * sizeof (Record *);
	traceprintf ("merge sort consumed %lu rows, payload %lu of %lu bytes; "
			"auxiliary pointer array %lu bytes is not included in MEMORY_SIZE\n",
			(unsigned long) (_consumed),
			(unsigned long) (bytes),
			(unsigned long) (MEMORY_SIZE),
			(unsigned long) (auxBytes));
	_inputSummary = summary.release ();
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

	_plan->_finishedComparisons = _comparisons;
	_plan->_finishedFieldComparisons = _fieldComparisons;
	delete _inputSummary;
	_inputSummary = NULL;

	printStats ();

	traceprintf ("produced %lu of %lu rows\n",
			(unsigned long) (_produced),
			(unsigned long) (_consumed));
} // SortIterator::~SortIterator

Record * SortIterator::next ()
{
	TRACE (false);

	if (_produced >= _rows.size ())
		return NULL;

	Record * const row = _rows [_produced];
	_rows [_produced] = NULL;  // caller owns it; do not keep a dangling alias
	++ _produced;
	return row;
} // SortIterator::next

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

	try
	{
	if (_plan->_defect == SortDropLast)
	{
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
void SortIterator::sortRows ()
{
	size_t const n = _rows.size ();
	if (n < 2)
		return;

	std::vector<Record *> aux (n, (Record *) NULL);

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
			mergeRange (aux, left, mid, right);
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
} // SortIterator::sortRows

void SortIterator::mergeRange (std::vector<Record *> & aux,
		size_t const left, size_t const mid, size_t const right)
{
	if (mid <= left  ||  right <= mid)
		return;

	for (size_t i = left;  i < right;  ++ i)
		aux [i] = _rows [i];

	size_t i = left;
	size_t j = mid;
	size_t k = left;
	while (i < mid  &&  j < right)
	{
		// Count only comparisons performed by the sort itself.
		int const cmp = compareRows (* aux [i], * aux [j]);
		if (cmp <= 0)
			_rows [k ++] = aux [i ++];  // stable: the earlier record wins ties
		else
			_rows [k ++] = aux [j ++];
	}
	while (i < mid)
		_rows [k ++] = aux [i ++];
	while (j < right)
		_rows [k ++] = aux [j ++];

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
	double const lower = log2Factorial (_output);
	fprintf (stderr,
			"sort-stats input=%lu output=%lu produced=%lu comparisons=%lu log2_n_factorial=%.10f\n",
			(unsigned long) _consumed,
			(unsigned long) _output,
			(unsigned long) _produced,
			(unsigned long) _comparisons,
			lower);
	if (_output >= 2  &&  lower > 0.0)
		fprintf (stderr,
				"sort-stats-ratio comparisons_over_log2_n_factorial=%.10f\n",
				(double) _comparisons / lower);
	fprintf (stderr, "sort-stats-fields field_comparisons=%lu\n",
			(unsigned long) _fieldComparisons);
	fprintf (stderr,
			"sort-stats-note log2(N!) is the information-theoretic lower bound on the "
			"worst-case number of comparisons for sorting N distinct keys. A single run "
			"need not equal it. The ratio is omitted when N < 2 to avoid division by zero. "
			"comparisons counts one key tuple. field_comparisons counts columns examined "
			"inside those tuples and does not include witness checks.\n");
	fflush (stderr);
} // SortIterator::printStats
