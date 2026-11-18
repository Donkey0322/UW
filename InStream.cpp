#include "InStream.h"

InStreamPlan::InStreamPlan (Plan * const input) : _input (input)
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
	return new InStreamIterator (this);
} // InStreamPlan::init

InStreamIterator::InStreamIterator (InStreamPlan const * const plan) :
	_plan (plan), _input (plan->_input->init ())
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
	return NULL;
} // InStreamIterator::next
