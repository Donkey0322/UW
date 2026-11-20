#pragma once

#include <string>
#include <vector>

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
	// Fixed rows report sizeof(Record)+width. A TSV file reports the next
	// row's planned accounted size, or Eof. At most one row is retained, and
	// only when that size fits in room. The batch stays in the sort.
	InputPeek peekNext (uint64_t const room);
	bool forEachRemainingSize (bool (* accept) (uint64_t bytes, void * arg),
			void * arg);
private:
	InputPeek peekTsv (uint64_t const room);
	Record * buildTsv (std::string const & line);
	void forgetSized ();

	ScanPlan const * const _plan;
	RowCount _count;
	FILE * _input;  // NULL when generating
	unsigned long _line;
	// One prefetched TSV row. It belongs to this scan until next() returns it.
	Record * _pending;
	bool _eof;
	// File is positioned at a data line whose planned size is _sizedBytes.
	// The characters are not retained.
	bool _sized;
	uint64_t _sizedBytes;
	long _sizedPos;
}; // class ScanIterator
