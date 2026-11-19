#pragma once

#include <string>
#include <vector>

#include "defs.h"

typedef uint32_t RowSize;

enum ReadStatus
{
	ReadOk,     // one full record
	ReadEof,    // clean end of file, including a short trailing fragment
	ReadError   // ferror; not a normal end of file
};

// One TSV column. null is the file's \N, which is not the same as text.
struct TsvField
{
	bool null;
	std::string text;
};

// A fixed-length byte string, or one TSV row of nullable columns.
// Fixed-length records are the phase-1 format. TSV records keep every column.
class Record
{
public:
	explicit Record (RowSize const size);
	explicit Record (std::vector<TsvField> const & fields);
	~Record ();

	void fillRandom ();                        // fixed records only: letters a-z
	int compare (Record const & other) const;  // whole record; not a sort statistic
	// keys == NULL compares the whole record. One call is one tuple comparison.
	// *fieldsCompared, when not NULL, counts columns actually examined.
	int compareKeys (Record const & other, std::vector<int> const * keys,
			uint64_t * fieldsCompared) const;
	bool write (FILE * const file) const;      // false if fwrite/fputc/ferror fails
	ReadStatus read (FILE * const file);       // fixed records; ReadEof is clean EOF
	RowSize size () const { return _size; }    // payload bytes, not a TSV header
	bool isTsv () const { return _tsv; }
	int columns () const;
	Record * clone () const;
	void encode (std::string & out) const;     // full row, including nulls and lengths
	void setFieldText (int const column, char const * const text);

	static int liveCount ();
	static size_t payloadAllocationCount ();   // fixed new byte[size] only

private:
	Record (Record const &);
	Record & operator = (Record const &);

	int compareFixed (Record const & other) const;
	int compareField (int const column, Record const & other) const;

	RowSize _size;
	byte * const _data;                        // NULL for a TSV row
	bool const _tsv;
	std::vector<TsvField> _fields;
}; // class Record
