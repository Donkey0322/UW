#include "Iterator.h"

// Pass-through operator that writes every row it sees to a file,
// one record per line, then hands the row on unchanged.
//
class WritePlan : public Plan
{
	friend class WriteIterator;
public:
	WritePlan (Plan * const input, char const * const outputPath);
	~WritePlan ();
	Iterator * init () const;
private:
	Plan * const _input;
	char const * const _outputPath;
}; // class WritePlan

class WriteIterator : public Iterator
{
public:
	WriteIterator (WritePlan const * const plan);
	~WriteIterator ();
	Record * next ();
private:
	WritePlan const * const _plan;
	Iterator * const _input;
	FILE * const _output;
	RowCount _count;
}; // class WriteIterator
