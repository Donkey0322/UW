#pragma once

#include <vector>

#include "Iterator.h"
#include "PlanTypes.h"

class MergeJoinPlan : public Plan
{
	friend class MergeJoinIterator;
public:
	MergeJoinPlan (Plan * const left, Plan * const right,
			std::vector<int> const & leftKeys, std::vector<int> const & rightKeys,
			JoinType const type = INNER);
	MergeJoinPlan (Plan * const left, Plan * const right, SetType const type);
	~MergeJoinPlan ();
	Iterator * init () const;
private:
	Plan * const _left;
	Plan * const _right;
	std::vector<int> const _leftKeys;
	std::vector<int> const _rightKeys;
	bool const _setOperation;
	int const _kind;
}; // class MergeJoinPlan

class MergeJoinIterator : public Iterator
{
public:
	MergeJoinIterator (MergeJoinPlan const * const plan);
	~MergeJoinIterator ();
	Record * next ();
private:
	MergeJoinPlan const * const _plan;
	Iterator * const _left;
	Iterator * const _right;
}; // class MergeJoinIterator
