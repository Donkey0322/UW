#pragma once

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
	int columnCount () const;
	PlanRecordKind recordKind () const { return _input->recordKind (); }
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
	void commit ();
private:
	void finishOutput ();  // flush once; safe to call again

	WritePlan const * const _plan;
	Iterator * const _input;
	FILE * _output;
	RowCount _count;
	bool _failed;
}; // class WriteIterator
