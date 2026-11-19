#include <stdio.h>

#include "InStream.h"

InStreamPlan::InStreamPlan (Plan * const input, std::vector<int> const & keys,
		SortMode const mode, int const counted)
	: _input (input), _keys (keys), _mode (mode), _counted (counted)
{
	TRACE (false);
} // InStreamPlan::InStreamPlan

InStreamPlan::~InStreamPlan ()
{
	TRACE (false);
	delete _input;
} // InStreamPlan::~InStreamPlan

Iterator * InStreamPlan::init () const
{
	TRACE (false);
	char message [128];
	snprintf (message, sizeof message, "InStreamPlan is not implemented (mode %d counted %d keys %d)",
			(int) _mode, _counted, (int) _keys.size ());
	throw PlanError (message);
} // InStreamPlan::init

InStreamIterator::InStreamIterator (InStreamPlan const * const plan)
	: _plan (plan), _input (plan->_input->init ())
{
	TRACE (false);
} // InStreamIterator::InStreamIterator

InStreamIterator::~InStreamIterator ()
{
	TRACE (false);
	delete _input;
} // InStreamIterator::~InStreamIterator

Record * InStreamIterator::next ()
{
	TRACE (false);
	(void) _plan;
	throw PlanError ("InStreamPlan is not implemented");
} // InStreamIterator::next
