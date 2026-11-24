#pragma once

#include <stdint.h>
#include <stdio.h>

#include "Record.h"

// One sorted run on disk. The bytes are the program's reads and writes.
// They are not a count of physical disk transfers.

class RunWriter
{
public:
	RunWriter (char const * const path, bool const tsv,
			uint32_t const fixedSize, uint32_t const columns);
	~RunWriter ();
	void write (Record const & row);
	void finish ();
	// File size. The 8-byte row count is counted once.
	uint64_t bytesWritten () const { return _bytes; }
	// Every byte passed to fwrite, including the row-count rewrite in finish().
	uint64_t fwriteBytes () const { return _finished ? _fwrite : _bytes; }
	static uint64_t bufferBytes ();
private:
	FILE * _file;
	char * _buffer;
	uint64_t _bytes;
	uint64_t _fwrite;
	uint64_t _rows;
	bool _tsv;
	uint32_t _fixedSize;
	uint32_t _columns;
	bool _finished;
}; // class RunWriter

class RunReader
{
public:
	explicit RunReader (char const * const path);
	~RunReader ();
	// NULL after exactly the records the header promised.
	// A short file, a bad magic, or a partial record throws PlanError.
	Record * next ();
	// Rows still unread. Zero after the promised records are consumed.
	uint64_t remaining () const { return _left; }
	uint64_t bytesRead () const { return _bytes; }
	uint64_t rowCount () const { return _rows; }
	bool tsv () const { return _tsv; }
	uint32_t fixedSize () const { return _fixedSize; }
	uint32_t columns () const { return _columns; }
	static uint64_t bufferBytes ();
private:
	FILE * _file;
	char * _buffer;
	uint64_t _bytes;
	uint64_t _rows;
	uint64_t _left;
	bool _tsv;
	uint32_t _fixedSize;
	uint32_t _columns;
}; // class RunReader
