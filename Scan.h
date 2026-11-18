#include "Iterator.h"

class ScanPlan : public Plan
{
	friend class ScanIterator;
public:
	ScanPlan (RowCount const count, RowSize const size,
			char const * const inputPath = NULL);  // NULL: generate random rows
	~ScanPlan ();
	Iterator * init () const;
private:
	RowCount const _count;
	RowSize const _size;
	char const * const _inputPath;
}; // class ScanPlan

class ScanIterator : public Iterator
{
public:
	ScanIterator (ScanPlan const * const plan);
	~ScanIterator ();
	Record * next ();
private:
	ScanPlan const * const _plan;
	RowCount _count;
	FILE * _input;  // NULL when generating
}; // class ScanIterator
