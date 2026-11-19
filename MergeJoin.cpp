#include <stdio.h>

#include "MergeJoin.h"

MergeJoinPlan::MergeJoinPlan (Plan * const left, Plan * const right,
		std::vector<int> const & leftKeys, std::vector<int> const & rightKeys,
		JoinType const type)
	: _left (left), _right (right), _leftKeys (leftKeys), _rightKeys (rightKeys),
	  _setOperation (false), _kind ((int) type)
{
	TRACE (false);
} // MergeJoinPlan::MergeJoinPlan

MergeJoinPlan::MergeJoinPlan (Plan * const left, Plan * const right,
		SetType const type)
	: _left (left), _right (right), _leftKeys (), _rightKeys (),
	  _setOperation (true), _kind ((int) type)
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
	char message [160];
	snprintf (message, sizeof message,
			"MergeJoinPlan is not implemented (%s %d, keys %d/%d)",
			_setOperation ? "set" : "join", _kind,
			(int) _leftKeys.size (), (int) _rightKeys.size ());
	throw PlanError (message);
} // MergeJoinPlan::init

MergeJoinIterator::MergeJoinIterator (MergeJoinPlan const * const plan)
	: _plan (plan), _left (plan->_left->init ()), _right (plan->_right->init ())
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
	(void) _plan;
	throw PlanError ("MergeJoinPlan is not implemented");
} // MergeJoinIterator::next
