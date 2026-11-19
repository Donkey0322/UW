#pragma once

#include <string>

#include "Iterator.h"
#include "PlanTypes.h"

class FilterPlan : public Plan
{
	friend class FilterIterator;
public:
	FilterPlan (Plan * const input, int const column, Op const op,
			char const * const value);
	~FilterPlan ();
	Iterator * init () const;
private:
	Plan * const _input;
	int const _column;
	Op const _op;
	std::string const _value;
}; // class FilterPlan

class FilterIterator : public Iterator
{
public:
	FilterIterator (FilterPlan const * const plan);
	~FilterIterator ();
	Record * next ();
private:
	FilterPlan const * const _plan;
	Iterator * const _input;
}; // class FilterIterator
