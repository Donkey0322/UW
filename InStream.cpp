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
	: _input (input), _keys (keys), _outputKeys (), _mode (mode), _counted (counted),
	  _countFault (CountFaultNone), _defect (InStreamOk)
{
	TRACE (false);
	if (_mode != DISTINCT  &&  _mode != COUNT)
	{
		char message [160];
		snprintf (message, sizeof message,
				"InStreamPlan mode %d counted %d is not implemented",
				(int) _mode, _counted);
		throw PlanError (message);
	}
	if (_mode == DISTINCT)
		requireDistinctKeys (_keys, _input->columnCount ());
	else
	{
		requireCountPlan (_keys, _counted, _input->columnCount ());
		_outputKeys = countOutputKeys (_keys.size ());
	}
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
	if (_mode == COUNT)
		return (int) _keys.size () + 1;
	return _input->columnCount ();
} // InStreamPlan::columnCount

InStreamIterator::InStreamIterator (InStreamPlan const * const plan)
	: _plan (plan), _input (NULL), _hold (NULL), _emitNext (NULL),
	  _inputSummary (NULL), _read (0), _emitted (0), _comparisons (0),
	  _removed (0), _finished (false), _defectUsed (false),
	  _observed (false), _observedHash1 (0), _observedHash2 (0),
	  _countKey (NULL), _groupComparisons (0), _groupCount (0), _groupRows (0),
	  _groupsEmitted (0), _countOpen (false), _countEof (false),
	  _countFaultUsed (false)
{
	TRACE (false);
	_input = plan->_input->init ();
} // InStreamIterator::InStreamIterator

InStreamIterator::~InStreamIterator ()
{
	TRACE (false);
	delete _hold;
	_hold = NULL;
	delete _countKey;
	_countKey = NULL;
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
	if (_countKey != NULL)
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

void InStreamIterator::replaceCountKey (Record * const key)
{
	delete _countKey;
	_countKey = key;
} // InStreamIterator::replaceCountKey

void InStreamIterator::addGroupRow (Record const & row)
{
	if (countRowContributes (row, _plan->_counted, _plan->_countFault))
		bumpCount (_groupCount);
	++ _groupRows;
	if (_plan->_countFault == CountFaultOverflow  &&  _groupRows == 1)
		_groupCount = ~(uint64_t) 0;
} // InStreamIterator::addGroupRow

Record * InStreamIterator::closeGroup (bool const atEnd)
{
	CountFault const fault = _plan->_countFault;
	if (countSkip (_groupCount, fault, atEnd))
		return NULL;
	uint64_t const shown = countShown (_groupCount, fault, _groupsEmitted);
	Record * const out = countMakeOutput (* _countKey, shown);
	++ _groupsEmitted;
	return out;
} // InStreamIterator::closeGroup

Record * InStreamIterator::handoffCount (RecordGuard & owned, bool const atEnd)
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
		_emitNext = owned.get ()->clone ();
	}
	if ( ! _countFaultUsed  &&  fault == CountFaultDisorder  &&  ! atEnd)
	{
		_countFaultUsed = true;
		_emitNext = owned.handoff ();
		return NULL;
	}
	++ _emitted;
	return owned.handoff ();
} // InStreamIterator::handoffCount

Record * InStreamIterator::nextCountBody ()
{
	if (_emitNext != NULL)
		return takeRepeat ();
	if (_countEof)
	{
		countObserveFinish (_obs, _sortedRun, _aggregateRun);
		finishInput ();
		return NULL;
	}

	std::vector<int> const & keys = _plan->_keys;
	for (;;)
	{
		Record * const raw = _input->next ();
		if (raw == NULL)
		{
			if ( ! _countOpen)
			{
				_countEof = true;
				countObserveFinish (_obs, _sortedRun, _aggregateRun);
				finishInput ();
				return NULL;
			}
			Record * const out = closeGroup (true);
			RecordGuard emitted (out);
			_countOpen = false;
			replaceCountKey (NULL);
			_countEof = true;
			if (emitted.get () == NULL)
			{
				countObserveFinish (_obs, _sortedRun, _aggregateRun);
				finishInput ();
				return NULL;
			}
			return handoffCount (emitted, true);
		}
		RecordGuard owned (raw);
		++ _read;
		countObserveRow (_obs, * raw, keys, _plan->_counted, _sortedRun, _aggregateRun);
		if ( ! _countOpen)
		{
			replaceCountKey (countProject (* raw, keys));
			_groupCount = 0;
			_groupRows = 0;
			_countOpen = true;
			addGroupRow (* raw);
			continue;
		}
		++ _groupComparisons;
		++ _comparisons;
		int const cmp = countClassify (* _countKey, * raw, keys, _plan->_countFault);
		if (cmp > 0)
			throw PlanError ("InStream input is not sorted");
		if (cmp == 0)
		{
			addGroupRow (* raw);
			continue;
		}
		Record * const out = closeGroup (false);
		// Own the output before the next key is allocated, and drop the old
		// key first so the two projections are not both live.
		RecordGuard emitted (out);
		replaceCountKey (NULL);
		replaceCountKey (countProject (* raw, keys));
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
} // InStreamIterator::nextCountBody

Record * InStreamIterator::nextCount ()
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
} // InStreamIterator::nextCount

Record * InStreamIterator::next ()
{
	TRACE (false);
	if (_plan->_mode == COUNT)
		return nextCount ();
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

size_t InStreamIterator::residentRows () const
{
	return bufferedRows ();
} // InStreamIterator::residentRows

InputPeek InStreamIterator::peekNext (uint64_t const room)
{
	(void) room;
	if (_plan->_mode == COUNT)
	{
		if (_emitNext != NULL)
			return InputPeek::known ((uint64_t) _emitNext->accountedBytes ());
		if (_countEof)
			return InputPeek::eof ();
		return InputPeek::unknown ();
	}
	if (_finished  &&  _emitNext == NULL)
		return InputPeek::eof ();
	if (_emitNext != NULL)
		return InputPeek::known ((uint64_t) _emitNext->accountedBytes ());
	// A duplicate of the last emitted row is not this operator's next output.
	return InputPeek::unknown ();
} // InStreamIterator::peekNext
