#include <stdio.h>

#include "InStream.h"

static void requireDistinctKeys (std::vector<int> const & keys, int const columns)
{
	if (columns < 0)
		throw PlanError ("DISTINCT requires a known column count");
	for (size_t i = 0;  i < keys.size ();  ++ i)
	{
		if (keys [i] < 0  ||  keys [i] >= columns)
			throw PlanError ("invalid sort key");
	}
	if ((int) keys.size () != columns)
		throw PlanError ("DISTINCT requires every column as a key");
	for (int column = 0;  column < columns;  ++ column)
	{
		bool found = false;
		for (size_t i = 0;  i < keys.size ();  ++ i)
		{
			if (keys [i] == column)
				found = true;
		}
		if ( ! found)
			throw PlanError ("DISTINCT requires every column as a key");
	}
} // requireDistinctKeys

InStreamPlan::InStreamPlan (Plan * const input, std::vector<int> const & keys,
		SortMode const mode, int const counted)
try
	: _input (input), _keys (keys), _mode (mode), _counted (counted),
	  _defect (InStreamOk)
{
	TRACE (false);
	if (_mode != DISTINCT)
	{
		char message [160];
		snprintf (message, sizeof message,
				"InStreamPlan mode %d counted %d is not implemented",
				(int) _mode, _counted);
		throw PlanError (message);
	}
	requireDistinctKeys (_keys, _input->columnCount ());
}
catch (...)
{
	delete input;
	throw;
} // InStreamPlan::InStreamPlan

InStreamPlan::~InStreamPlan ()
{
	TRACE (false);
	delete _input;
} // InStreamPlan::~InStreamPlan

Iterator * InStreamPlan::init () const
{
	TRACE (false);
	return new InStreamIterator (this);
} // InStreamPlan::init

int InStreamPlan::columnCount () const
{
	return _input->columnCount ();
} // InStreamPlan::columnCount

InStreamIterator::InStreamIterator (InStreamPlan const * const plan)
	: _plan (plan), _input (NULL), _hold (NULL), _emitNext (NULL),
	  _inputSummary (NULL), _read (0), _emitted (0), _comparisons (0),
	  _removed (0), _finished (false), _defectUsed (false),
	  _observed (false), _observedHash1 (0), _observedHash2 (0)
{
	TRACE (false);
	_input = plan->_input->init ();
} // InStreamIterator::InStreamIterator

InStreamIterator::~InStreamIterator ()
{
	TRACE (false);
	delete _hold;
	_hold = NULL;
	delete _emitNext;
	_emitNext = NULL;
	delete _inputSummary;
	_inputSummary = NULL;
	delete _input;
	_input = NULL;
} // InStreamIterator::~InStreamIterator

size_t InStreamIterator::bufferedRows () const
{
	size_t n = 0;
	if (_hold != NULL)
		++ n;
	if (_emitNext != NULL)
		++ n;
	return n;
} // InStreamIterator::bufferedRows

void InStreamIterator::finishInput ()
{
	if (_finished)
		return;
	WitnessIterator * const witness = dynamic_cast <WitnessIterator *> (_input);
	if (witness != NULL  &&  _inputSummary == NULL)
		_inputSummary = witness->releaseRun ();
	_finished = true;
	delete _hold;
	_hold = NULL;
	if (_sortedRun.failed  ||  _distinctRun.failed)
		return;
	_sortedRun.complete = true;
	_distinctRun.complete = true;
} // InStreamIterator::finishInput

Record * InStreamIterator::takeRepeat ()
{
	Record * const row = _emitNext;
	_emitNext = NULL;
	++ _emitted;
	return row;
} // InStreamIterator::takeRepeat

void InStreamIterator::observeOrdered (Record const & row)
{
	Record::failArmedAlloc (Record::AllocFailSummary);
	uint64_t hash1 = 0;
	uint64_t hash2 = 0;
	row.fingerprint (hash1, hash2);
	_sortedRun.sum1 += hash1;
	_sortedRun.sum2 += hash2;
	++ _sortedRun.count;
	if ( ! _observed  ||  hash1 != _observedHash1  ||  hash2 != _observedHash2)
	{
		_distinctRun.sum1 += hash1;
		_distinctRun.sum2 += hash2;
		++ _distinctRun.count;
	}
	_observed = true;
	_observedHash1 = hash1;
	_observedHash2 = hash2;
} // InStreamIterator::observeOrdered

bool InStreamIterator::reducerDrops (Record const & row, int const fullCmp)
{
	if (_hold == NULL)
		return false;
	if (_plan->_defect == InStreamFirstColumn)
	{
		std::vector<int> onlyFirst (1, 0);
		++ _comparisons;
		return _hold->compareKeys (row, & onlyFirst, NULL) == 0;
	}
	return fullCmp == 0;
} // InStreamIterator::reducerDrops

namespace
{

// Deletes a child row that next() has not handed to the caller.
class RecordGuard
{
public:
	explicit RecordGuard (Record * const row) : _row (row) {}
	~RecordGuard () { delete _row; }
	Record * get () const { return _row; }
	Record * handoff ()
	{
		Record * const row = _row;
		_row = NULL;
		return row;
	}
private:
	Record * _row;
	RecordGuard (RecordGuard const &);
	RecordGuard & operator = (RecordGuard const &);
}; // class RecordGuard

} // namespace

Record * InStreamIterator::readDistinct ()
{
	if (_emitNext != NULL)
		return takeRepeat ();
	if (_finished)
		return NULL;

	for (;;)
	{
		Record * const pulled = _input->next ();
		if (pulled == NULL)
		{
			if (_emitNext != NULL)
				return takeRepeat ();
			finishInput ();
			return NULL;
		}
		RecordGuard owned (pulled);
		++ _read;
		observeOrdered (* owned.get ());

		int fullCmp = -1;
		if (_hold != NULL)
		{
			++ _comparisons;
			fullCmp = _hold->compareKeys (* owned.get (), & _plan->_keys, NULL);
		}
		if (fullCmp > 0)
			throw PlanError ("InStream input is not sorted");
		if (reducerDrops (* owned.get (), fullCmp))
		{
			++ _removed;
			continue;
		}

		Record * const copy = owned.get ()->clone ();
		delete _hold;
		_hold = copy;

		InStreamDefect const defect = _plan->_defect;
		if ( ! _defectUsed  &&  defect != InStreamOk
				&&  defect != InStreamFirstColumn)
		{
			_defectUsed = true;
			if (defect == InStreamOmit)
				continue;
			if (defect == InStreamMutate)
				owned.get ()->setFieldText (0, "MUTATED");
			if (defect == InStreamRepeat)
				_emitNext = owned.get ()->clone ();
			if (defect == InStreamDisorder)
			{
				_emitNext = owned.handoff ();
				continue;
			}
		}

		++ _emitted;
		return owned.handoff ();
	}
} // InStreamIterator::readDistinct

Record * InStreamIterator::next ()
{
	TRACE (false);
	if (_sortedRun.failed  ||  _distinctRun.failed)
		throw PlanError ("distinct summary failed");
	try
	{
		return readDistinct ();
	}
	catch (...)
	{
		_sortedRun.failed = true;
		_distinctRun.failed = true;
		throw;
	}
} // InStreamIterator::next

InputPeek InStreamIterator::peekNext (uint64_t const room)
{
	(void) room;
	if (_finished  &&  _emitNext == NULL)
		return InputPeek::eof ();
	if (_emitNext != NULL)
		return InputPeek::known ((uint64_t) _emitNext->accountedBytes ());
	// A duplicate of the last emitted row is not this operator's next output.
	return InputPeek::unknown ();
} // InStreamIterator::peekNext
