#include "Write.h"

WritePlan::WritePlan (Plan * const input, char const * const outputPath)
	: _input (input), _outputPath (outputPath)
{
	TRACE (false);
} // WritePlan::WritePlan

WritePlan::~WritePlan ()
{
	TRACE (false);
	delete _input;
} // WritePlan::~WritePlan

Iterator * WritePlan::init () const
{
	TRACE (false);
	return new WriteIterator (this);
} // WritePlan::init

WriteIterator::WriteIterator (WritePlan const * const plan) :
	_plan (plan), _input (plan->_input->init ()),
	_output (fopen (plan->_outputPath, "w")), _count (0)
{
	TRACE (false);
	FinalAssert (_output != NULL);
} // WriteIterator::WriteIterator

WriteIterator::~WriteIterator ()
{
	TRACE (false);

	delete _input;
	fclose (_output);

	traceprintf ("wrote %lu rows into %s\n",
			(unsigned long) (_count), _plan->_outputPath);
} // WriteIterator::~WriteIterator

Record * WriteIterator::next ()
{
	TRACE (false);

	Record * const row = _input->next ();
	if (row == NULL)  return NULL;

	row->write (_output);
	++ _count;
	return row;
} // WriteIterator::next
