#include <stdio.h>

#include "Write.h"

static PlanError writeError (char const * const path)
{
	char message [768];
	char const * const prefix = "cannot write output file ";
	size_t i = 0;
	for (;  prefix [i] != '\0'  &&  i + 1 < sizeof message;  ++ i)
		message [i] = prefix [i];
	if (path != NULL)
	{
		for (size_t j = 0;  path [j] != '\0'  &&  i + 1 < sizeof message;  ++ j, ++ i)
			message [i] = path [j];
	}
	message [i] = '\0';
	return PlanError (message);
} // writeError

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

int WritePlan::columnCount () const
{
	return _input->columnCount ();
} // WritePlan::columnCount

WriteIterator::WriteIterator (WritePlan const * const plan) :
	_plan (plan), _input (plan->_input->init ()),
	_output (NULL), _count (0), _failed (false)
{
	TRACE (false);
	_output = fopen (plan->_outputPath, "w");
	if (_output == NULL)
	{
		// The child iterator is already owned. The constructor has not
		// finished, so the destructor will not run; delete the child here.
		delete _input;
		throw writeError (plan->_outputPath);
	}
} // WriteIterator::WriteIterator

WriteIterator::~WriteIterator ()
{
	TRACE (false);

	delete _input;
	if (_output != NULL)
	{
		// next () reports flush errors when the input is exhausted.
		// Closing here must not throw, including when the caller stops early.
		fclose (_output);
		_output = NULL;
	}

	traceprintf ("wrote %lu rows into %s\n",
			(unsigned long) (_count), _plan->_outputPath);
} // WriteIterator::~WriteIterator

Record * WriteIterator::next ()
{
	TRACE (false);

	Record * const row = _input->next ();
	if (row == NULL)
	{
		// Callers such as the public test runner loop on next () and never
		// call run () or commit (). The finishing next () has to flush.
		finishOutput ();
		return NULL;
	}

	try
	{
		if ( ! row->write (_output)  ||  ferror (_output))
			throw writeError (_plan->_outputPath);
	}
	catch (...)
	{
		delete row;  // this call still owns the record
		throw;
	}

	++ _count;
	return row;
} // WriteIterator::next

void WriteIterator::commit ()
{
	// Optional. next () already finishes a full consumption. Calling this
	// again after success does nothing; calling it again after a failure
	// reports that same failure.
	finishOutput ();
} // WriteIterator::commit

void WriteIterator::finishOutput ()
{
	if (_failed)
		throw writeError (_plan->_outputPath);
	if (_output == NULL)
		return;

	FILE * const file = _output;
	_output = NULL;  // destructor and a later commit must not close it again
	bool bad = (fflush (file) == EOF)  ||  (ferror (file) != 0);
	if (fclose (file) == EOF)
		bad = true;
	if (bad)
	{
		_failed = true;
		throw writeError (_plan->_outputPath);
	}
} // WriteIterator::finishOutput
