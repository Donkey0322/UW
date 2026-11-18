#pragma once

#include "defs.h"

typedef uint32_t RowSize;

// A data record: one fixed-size string of random letters a-z.
class Record
{
public:
	Record (RowSize const size);
	~Record ();

	void fillRandom ();                        // random letters a-z
	int compare (Record const & other) const;  // <0, 0, >0 like memcmp
	void write (FILE * const file) const;      // one line in the file
	bool read (FILE * const file);             // next line; false at end of file
	RowSize size () const { return _size; }    // bytes per record

private:
	RowSize const _size;
	byte * const _data;
}; // class Record
