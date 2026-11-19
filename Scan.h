#pragma once

#include <string>

#include "Iterator.h"

// Fixed-length input (generate, or a file of size-byte records) is separate
// from TSV. ScanPlan(count, size) and ScanPlan(count, size, path) stay on
// the fixed-length path. ScanPlan(path) is the only TSV reader.
enum ScanKind
{
	ScanGenerate,
	ScanFixed,
	ScanTsv
};

class ScanPlan : public Plan
{
	friend class ScanIterator;
public:
	ScanPlan (RowCount const count, RowSize const size,
			char const * const inputPath = NULL);  // NULL: generate random rows
	explicit ScanPlan (char const * const path);   // TSV table, header included
	~ScanPlan ();
	Iterator * init () const;
	int columnCount () const;
private:
	ScanKind const _kind;
	RowCount const _count;
	RowSize const _size;
	std::string const _path;
	int const _columns;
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
	unsigned long _line;
}; // class ScanIterator
