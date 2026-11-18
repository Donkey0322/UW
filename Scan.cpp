#include "Scan.h"

ScanPlan::ScanPlan (RowCount const count, RowSize const size,
		char const * const inputPath)
	: _count (count), _size (size), _inputPath (inputPath)
{
	TRACE (false);
} // ScanPlan::ScanPlan

ScanPlan::~ScanPlan ()
{
	TRACE (false);
} // ScanPlan::~ScanPlan

Iterator * ScanPlan::init () const
{
	TRACE (false);
	return new ScanIterator (this);
} // ScanPlan::init

ScanIterator::ScanIterator (ScanPlan const * const plan) :
	_plan (plan), _count (0), _input (NULL)
{
	TRACE (false);
	if (_plan->_inputPath != NULL)
	{
		_input = fopen (_plan->_inputPath, "r");
		FinalAssert (_input != NULL);
	}
} // ScanIterator::ScanIterator

ScanIterator::~ScanIterator ()
{
	TRACE (false);
	if (_input != NULL)  fclose (_input);
	traceprintf ("produced %lu of %lu rows\n",
			(unsigned long) (_count),
			(unsigned long) (_plan->_count));
} // ScanIterator::~ScanIterator

Record * ScanIterator::next ()
{
	TRACE (false);

	if (_count >= _plan->_count)
		return NULL;

	// one record, either read from the input file or generated
	Record * const row = new Record (_plan->_size);
	if (_input != NULL)
	{
		if ( ! row->read (_input))  // file ran out before count
		{
			delete row;
			return NULL;
		}
	}
	else
		row->fillRandom ();

	++ _count;
	return row;
} // ScanIterator::next
