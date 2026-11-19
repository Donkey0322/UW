#include <stdio.h>

#include "Filter.h"

FilterPlan::FilterPlan (Plan * const input, int const column, Op const op,
		char const * const value)
	: _input (input), _column (column), _op (op),
	  _value (value == NULL ? "" : value)
{
	TRACE (false);
} // FilterPlan::FilterPlan

FilterPlan::~FilterPlan ()
{
	TRACE (false);
	delete _input;
} // FilterPlan::~FilterPlan

Iterator * FilterPlan::init () const
{
	TRACE (false);
	char message [192];
	snprintf (message, sizeof message, "FilterPlan is not implemented (column %d op %d value %s)",
			_column, (int) _op, _value.c_str ());
	throw PlanError (message);
} // FilterPlan::init

FilterIterator::FilterIterator (FilterPlan const * const plan)
	: _plan (plan), _input (plan->_input->init ())
{
	TRACE (false);
} // FilterIterator::FilterIterator

FilterIterator::~FilterIterator ()
{
	TRACE (false);
	delete _input;
} // FilterIterator::~FilterIterator

Record * FilterIterator::next ()
{
	TRACE (false);
	// init () already refuses to build this iterator. next () must not
	// report an empty result if it is ever reached.
	(void) _plan;
	throw PlanError ("FilterPlan is not implemented");
} // FilterIterator::next
