#include "Iterator.h"

class MergeJoinPlan : public Plan
{
	friend class MergeJoinIterator;
public:
	MergeJoinPlan (Plan * const left, Plan * const right);
	~MergeJoinPlan ();
	Iterator * init () const;
private:
	Plan * const _left;
	Plan * const _right;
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
