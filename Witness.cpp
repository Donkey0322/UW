#include "Witness.h"

WitnessPlan::WitnessPlan (Plan * const input) : _input (input)
{
	TRACE (false);
} // WitnessPlan::WitnessPlan

WitnessPlan::~WitnessPlan ()
{
	TRACE (false);
	delete _input;
} // WitnessPlan::~WitnessPlan

Iterator * WitnessPlan::init () const
{
	TRACE (false);
	return new WitnessIterator (this);
} // WitnessPlan::init

WitnessIterator::WitnessIterator (WitnessPlan const * const plan) :
	_plan (plan), _input (plan->_input->init ())
{
	TRACE (false);
} // WitnessIterator::WitnessIterator

WitnessIterator::~WitnessIterator ()
{
	TRACE (false);
	delete _input;
} // WitnessIterator::~WitnessIterator

Record * WitnessIterator::next ()
{
	TRACE (false);
	return NULL;
} // WitnessIterator::next
