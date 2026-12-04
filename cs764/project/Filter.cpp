#include <string.h>

#include <new>

#include "Filter.h"
#include "Witness.h"

// Same hook Sort.cpp defines. Phase 4 marks this iterator object so a
// measurement can exclude it without a fixed size subtraction.
extern "C" void (* cs764_alloc_phase_hook) (int);

static void noteOperatorPhase (int const phase)
{
	if (cs764_alloc_phase_hook != NULL)
		cs764_alloc_phase_hook (phase);
} // noteOperatorPhase

void * FilterIterator::operator new (size_t const bytes)
{
	noteOperatorPhase (4);
	try
	{
		void * const pointer = ::operator new (bytes);
		noteOperatorPhase (0);
		return pointer;
	}
	catch (...)
	{
		noteOperatorPhase (0);
		throw;
	}
} // FilterIterator::operator new

void FilterIterator::operator delete (void * const pointer) noexcept
{
	::operator delete (pointer);
} // FilterIterator::operator delete

// Reducer-only faults. The observer never reads this.
//  1  EQ is a prefix match
//  2  LT/LE/GT/GE run in the opposite direction
//  3  NE keeps NULL
//  4  CONTAINS requires the whole field
//  5  CONTAINS("") is false
//  6  IS_NULL and NOT_NULL are swapped
//  7  drop the first row the predicate accepts
//  8  emit the first accepted row twice
//  9  change a column the predicate did not read
// 10  emit two accepted rows in the other order
// 11  drop one raw row before the observer
// 12  drop the last accepted row
// 13  keep the first row the predicate rejects
extern "C" int cs764_filter_fault = 0;

namespace {

struct FieldView
{
	bool isNull;
	char const * data;
	size_t size;
};

FieldView viewField (Record const & row, int const column)
{
	if (column < 0  ||  column >= row.columns ())
		throw PlanError ("invalid filter column");

	FieldView view;
	view.isNull = false;
	view.data = NULL;
	view.size = 0;
	if ( ! row.isTsv ())
	{
		// A fixed-length record is one non-NULL byte string in column 0.
		if (column != 0)
			throw PlanError ("invalid filter column");
		view.data = reinterpret_cast <char const *> (row.fixedBytes ());
		view.size = row.size ();
		return view;
	}

	TsvField const & field = row.tsvFields () [(size_t) column];
	view.isNull = field.null;
	if ( ! field.null)
	{
		view.data = field.text.data ();
		view.size = field.text.size ();
	}
	return view;
} // viewField

// Same byte order as Record::compareField. The caller has a non-NULL field.
int compareLiteral (FieldView const & field, char const * const literal, size_t const length)
{
	char const * const data = field.data != NULL ? field.data : "";
	size_t const n = field.size < length ? field.size : length;
	int const cmp = n == 0 ? 0 : memcmp (data, literal, n);
	if (cmp != 0)
		return cmp < 0 ? -1 : 1;
	if (field.size < length)
		return -1;
	if (field.size > length)
		return 1;
	return 0;
} // compareLiteral

bool containsLiteral (FieldView const & field, char const * const literal, size_t const length)
{
	// An empty literal occurs in every non-NULL string, including an empty field.
	if (length == 0)
		return true;
	if (length > field.size  ||  field.data == NULL)
		return false;
	for (size_t i = 0;  i + length <= field.size;  ++ i)
	{
		if (memcmp (field.data + i, literal, length) == 0)
			return true;
	}
	return false;
} // containsLiteral

bool startsWithLiteral (FieldView const & field, char const * const literal, size_t const length)
{
	if (length > field.size)
		return false;
	if (length == 0)
		return true;
	if (field.data == NULL)
		return false;
	return memcmp (field.data, literal, length) == 0;
} // startsWithLiteral

// Independent of the reducer. Faults are not visible here.
bool observerKeeps (Op const op, FieldView const & field,
		char const * const literal, size_t const length)
{
	if (op == IS_NULL)
		return field.isNull;
	if (op == NOT_NULL)
		return ! field.isNull;
	// NULL fails equality, inequality, order, and CONTAINS.
	if (field.isNull)
		return false;
	int const cmp = compareLiteral (field, literal, length);
	if (op == EQ)
		return cmp == 0;
	if (op == NE)
		return cmp != 0;
	if (op == LT)
		return cmp < 0;
	if (op == LE)
		return cmp <= 0;
	if (op == GT)
		return cmp > 0;
	if (op == GE)
		return cmp >= 0;
	if (op == CONTAINS)
		return containsLiteral (field, literal, length);
	throw PlanError ("invalid filter operator");
} // observerKeeps

struct RowGuard
{
	explicit RowGuard (Record * const held) : row (held) {}
	~RowGuard () { delete row; }
	Record * release ()
	{
		Record * const held = row;
		row = NULL;
		return held;
	}
	Record * row;
};

} // namespace

int FilterIterator::_live = 0;

static Op requireOp (int const code)
{
	if (code < (int) EQ  ||  code > (int) NOT_NULL)
		throw PlanError ("invalid filter operator");
	return (Op) code;
} // requireOp

FilterPlan::FilterPlan (Plan * const input, int const column, Op const op,
		char const * const value)
	: FilterPlan (input, column, (int) op, value)
{
} // FilterPlan::FilterPlan

FilterPlan::FilterPlan (Plan * const input, int const column, int const code,
		char const * const value)
try
	: _input (input), _column (column), _op (requireOp (code)), _value ()
{
	TRACE (false);
	// A throw skips this destructor. The function catch releases the child
	// already taken, including a throw from the literal string.
	if (_input == NULL)
		throw PlanError ("filter input is missing");
	if (_column < 0)
		throw PlanError ("invalid filter column");
	int const width = _input->columnCount ();
	if (width >= 0  &&  _column >= width)
		throw PlanError ("invalid filter column");
	// IS_NULL and NOT_NULL ignore the pointer, including NULL.
	// Every other operator rejects a missing literal. "" is a value.
	if (_op != IS_NULL  &&  _op != NOT_NULL)
	{
		if (value == NULL)
			throw PlanError ("filter value is missing");
		_value.assign (value);
	}
}
catch (...)
{
	delete input;
	throw;
} // FilterPlan::FilterPlan

FilterPlan::~FilterPlan ()
{
	TRACE (false);
	delete _input;
} // FilterPlan::~FilterPlan

int FilterPlan::columnCount () const
{
	return _input->columnCount ();
} // FilterPlan::columnCount

Iterator * FilterPlan::init () const
{
	TRACE (false);
	Iterator * const child = _input->init ();
	try
	{
		return new FilterIterator (this, child);
	}
	catch (...)
	{
		delete child;
		throw;
	}
} // FilterPlan::init

FilterIterator::FilterIterator (FilterPlan const * const plan, Iterator * const input)
	: _plan (plan), _input (input), _done (false), _failed (false),
	  _preskipped (false), _droppedPass (false), _keptFail (false),
	  _reads (0), _peakLive (0), _repeat (NULL), _holdLast (NULL),
	  _holdSwap (NULL), _ready (NULL), _raw (), _expected ()
{
	TRACE (false);
	++ _live;
} // FilterIterator::FilterIterator

FilterIterator::~FilterIterator ()
{
	TRACE (false);
	delete _repeat;
	_repeat = NULL;
	delete _holdLast;
	_holdLast = NULL;
	delete _holdSwap;
	_holdSwap = NULL;
	delete _ready;
	_ready = NULL;
	delete _input;
	-- _live;
} // FilterIterator::~FilterIterator

void FilterIterator::notePeak ()
{
	int const live = Record::liveCount ();
	if (live > _peakLive)
		_peakLive = live;
} // FilterIterator::notePeak

void FilterIterator::observe (Record const & row)
{
	// The column is checked before the row is counted. A missing column is
	// an error, not a rejected row.
	FieldView const field = viewField (row, _plan->_column);
	witnessMixRow (row, _raw.sum1, _raw.sum2);
	++ _raw.count;
	char const * const literal = _plan->_value.data ();
	size_t const length = _plan->_value.size ();
	if ( ! observerKeeps (_plan->_op, field, literal, length))
		return;
	uint64_t hash1 = 0;
	uint64_t hash2 = 0;
	row.fingerprint (hash1, hash2);
	witnessAccumulate (_expected.sum1, _expected.sum2, hash1, hash2);
	++ _expected.count;
} // FilterIterator::observe

bool FilterIterator::reducerKeeps (Record const & row) const
{
	FieldView const field = viewField (row, _plan->_column);
	char const * const literal = _plan->_value.data ();
	size_t const length = _plan->_value.size ();
	int const fault = cs764_filter_fault;
	Op op = _plan->_op;

	if (fault == 6)
	{
		if (op == IS_NULL)
			op = NOT_NULL;
		else if (op == NOT_NULL)
			op = IS_NULL;
	}
	if (op == IS_NULL)
		return field.isNull;
	if (op == NOT_NULL)
		return ! field.isNull;
	if (fault == 3  &&  op == NE  &&  field.isNull)
		return true;
	if (field.isNull)
		return false;
	if (fault == 1  &&  op == EQ)
		return startsWithLiteral (field, literal, length);
	if (fault == 5  &&  op == CONTAINS  &&  length == 0)
		return false;
	if (fault == 4  &&  op == CONTAINS)
		return compareLiteral (field, literal, length) == 0;
	if (fault == 2)
	{
		if (op == LT)
			op = GT;
		else if (op == GT)
			op = LT;
		else if (op == LE)
			op = GE;
		else if (op == GE)
			op = LE;
	}

	int const cmp = compareLiteral (field, literal, length);
	if (op == EQ)
		return cmp == 0;
	if (op == NE)
		return cmp != 0;
	if (op == LT)
		return cmp < 0;
	if (op == LE)
		return cmp <= 0;
	if (op == GT)
		return cmp > 0;
	if (op == GE)
		return cmp >= 0;
	if (op == CONTAINS)
		return containsLiteral (field, literal, length);
	throw PlanError ("invalid filter operator");
} // FilterIterator::reducerKeeps

void FilterIterator::seal ()
{
	WitnessIterator * const witness = dynamic_cast <WitnessIterator *> (_input);
	if (witness != NULL)
	{
		WitnessRun const & child = witness->emittedRun ();
		// A row dropped before observe is in the child witness and missing
		// here. Matching the two summaries would hide that skip.
		if ( ! child.complete  ||  child.failed
				||  child.count != _raw.count
				||  child.sum1 != _raw.sum1
				||  child.sum2 != _raw.sum2)
		{
			_raw.failed = true;
			_expected.failed = true;
			_raw.complete = false;
			_expected.complete = false;
			_failed = true;
			_done = true;
			throw PlanError ("filter input summary changed");
		}
	}
	_raw.complete = true;
	_expected.complete = true;
	_raw.failed = false;
	_expected.failed = false;
	_done = true;
} // FilterIterator::seal

InputPeek FilterIterator::peekNext (uint64_t const room)
{
	if (_failed)
		throw PlanError ("filter failed");
	if (_ready != NULL)
	{
		// Already pulled under an earlier, larger room. Do not allocate
		// another copy, and do not drop the row.
		uint64_t const bytes = (uint64_t) _ready->accountedBytes ();
		if (bytes > room)
			return InputPeek::needRoom ();
		return InputPeek::known (bytes);
	}
	if (_done)
		return InputPeek::eof ();
	// Fault paths keep extra rows. Their next output is not a single pull.
	if (cs764_filter_fault != 0  ||  _repeat != NULL
			||  _holdLast != NULL  ||  _holdSwap != NULL)
		return InputPeek::unknown ();
	try
	{
		for (;;)
		{
			// Size the next child row before reading it. A short rejected
			// row must not authorize an unbounded next() that then retains
			// a later passing row larger than room.
			InputPeek const child = _input->peekNext (room);
			if (child.kind == InputPeekUnknown)
				return InputPeek::unknown ();
			if (child.kind == InputPeekNeedRoom)
				return InputPeek::needRoom ();
			if (child.kind == InputPeekEof)
			{
				Record * const tail = next ();
				if (tail == NULL)
					return InputPeek::eof ();
				_ready = tail;
				uint64_t const held = (uint64_t) _ready->accountedBytes ();
				if (held > room)
					return InputPeek::needRoom ();
				return InputPeek::known (held);
			}
			if (child.kind == InputPeekKnown  &&  child.bytes > room)
				return InputPeek::needRoom ();
			Record * const incoming = _input->next ();
			if (incoming == NULL)
			{
				seal ();
				return InputPeek::eof ();
			}
			++ _reads;
			notePeak ();
			observe (* incoming);
			if ( ! reducerKeeps (* incoming))
			{
				delete incoming;
				continue;
			}
			uint64_t const bytes = (uint64_t) incoming->accountedBytes ();
			if (bytes > room)
			{
				// The child's bound was smaller than the row. Keep it so
				// the row is not lost, but do not report it as fitting.
				_ready = incoming;
				return InputPeek::needRoom ();
			}
			_ready = incoming;
			return InputPeek::known (bytes);
		}
	}
	catch (...)
	{
		_failed = true;
		_raw.failed = true;
		_expected.failed = true;
		_raw.complete = false;
		_expected.complete = false;
		throw;
	}
} // FilterIterator::peekNext

Record * FilterIterator::next ()
{
	TRACE (false);
	if (_failed)
		throw PlanError ("filter failed");
	if (_ready != NULL)
	{
		Record * const held = _ready;
		_ready = NULL;
		return held;
	}
	if (_done)
		return NULL;
	// A duplicate, or the earlier row of a swapped pair, was already observed.
	if (_repeat != NULL)
	{
		Record * const extra = _repeat;
		_repeat = NULL;
		return extra;
	}

	try
	{
		for (;;)
		{
			if (cs764_filter_fault == 11  &&  ! _preskipped)
			{
				_preskipped = true;
				Record * const skipped = _input->next ();
				if (skipped != NULL)
				{
					++ _reads;
					notePeak ();
					delete skipped;
				}
				else
				{
					seal ();
					return NULL;
				}
			}

			Record * const incoming = _input->next ();
			if (incoming == NULL)
			{
				if (_holdSwap != NULL)
				{
					Record * const pending = _holdSwap;
					_holdSwap = NULL;
					return pending;
				}
				if (_holdLast != NULL)
				{
					delete _holdLast;
					_holdLast = NULL;
				}
				seal ();
				return NULL;
			}
			++ _reads;
			notePeak ();
			RowGuard guard (incoming);
			observe (* guard.row);

			bool keep = reducerKeeps (* guard.row);
			if (keep  &&  cs764_filter_fault == 7  &&  ! _droppedPass)
			{
				_droppedPass = true;
				keep = false;
			}
			if ( ! keep  &&  cs764_filter_fault == 13  &&  ! _keptFail)
			{
				_keptFail = true;
				keep = true;
			}
			if ( ! keep)
				continue;

			if (cs764_filter_fault == 9)
			{
				int const victim = _plan->_column == 0 ? 1 : 0;
				if (victim < guard.row->columns ())
					guard.row->setFieldText (victim, "MUTATED");
			}
			if (cs764_filter_fault == 12)
			{
				Record * const previous = _holdLast;
				_holdLast = guard.release ();
				if (previous != NULL)
					return previous;
				continue;
			}
			if (cs764_filter_fault == 10)
			{
				if (_holdSwap == NULL)
				{
					_holdSwap = guard.release ();
					continue;
				}
				Record * const earlier = _holdSwap;
				_holdSwap = NULL;
				_repeat = earlier;
				return guard.release ();
			}
			if (cs764_filter_fault == 8  &&  _repeat == NULL)
				_repeat = guard.row->clone ();
			return guard.release ();
		}
	}
	catch (...)
	{
		_failed = true;
		_raw.failed = true;
		_expected.failed = true;
		_raw.complete = false;
		_expected.complete = false;
		throw;
	}
} // FilterIterator::next
