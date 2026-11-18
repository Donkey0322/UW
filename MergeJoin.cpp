#include "MergeJoin.h"

MergeJoinPlan::MergeJoinPlan (Plan * const left, Plan * const right)
	: _left (left), _right (right)
{
	TRACE (false);
} // MergeJoinPlan::MergeJoinPlan

MergeJoinPlan::~MergeJoinPlan ()
{
	TRACE (false);
	delete _left;
	delete _right;
} // MergeJoinPlan::~MergeJoinPlan

Iterator * MergeJoinPlan::init () const
{
	TRACE (false);
	return new MergeJoinIterator (this);
} // MergeJoinPlan::init

MergeJoinIterator::MergeJoinIterator (MergeJoinPlan const * const plan) :
	_plan (plan),
	_left (plan->_left->init ()), _right (plan->_right->init ())
{
	TRACE (false);
} // MergeJoinIterator::MergeJoinIterator

MergeJoinIterator::~MergeJoinIterator ()
{
	TRACE (false);
	delete _left;
	delete _right;
} // MergeJoinIterator::~MergeJoinIterator

Record * MergeJoinIterator::next ()
{
	TRACE (false);
	return NULL;
} // MergeJoinIterator::next
