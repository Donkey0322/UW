#pragma once

#include <vector>

#include "Iterator.h"
#include "PlanTypes.h"

class InStreamPlan : public Plan
{
	friend class InStreamIterator;
public:
	InStreamPlan (Plan * const input, std::vector<int> const & keys,
			SortMode const mode, int const counted = ALL_ROWS);
	~InStreamPlan ();
	Iterator * init () const;
private:
	Plan * const _input;
	std::vector<int> const _keys;
	SortMode const _mode;
	int const _counted;
}; // class InStreamPlan

class InStreamIterator : public Iterator
{
public:
	InStreamIterator (InStreamPlan const * const plan);
	~InStreamIterator ();
	Record * next ();
private:
	InStreamPlan const * const _plan;
	Iterator * const _input;
}; // class InStreamIterator
