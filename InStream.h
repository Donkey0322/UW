#include "Iterator.h"

class InStreamPlan : public Plan
{
	friend class InStreamIterator;
public:
	InStreamPlan (Plan * const input);
	~InStreamPlan ();
	Iterator * init () const;
private:
	Plan * const _input;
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
