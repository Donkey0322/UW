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
	explicit Record (std::vector<TsvField> && fields);
	~Record ();

	void fillRandom ();                        // fixed records only: letters a-z
	int compare (Record const & other) const;  // whole record; not a sort statistic
	// keys == NULL compares the whole record. One call is one tuple comparison.
	// *fieldsCompared, when not NULL, counts columns actually examined.
	int compareKeys (Record const & other, std::vector<int> const * keys,
			uint64_t * fieldsCompared) const;
	// One column of this record against one column of the other. A fixed
	// record has only column 0. NULL sorts before every string.
	int compareColumn (int const column, Record const & other,
			int const otherColumn) const;
	bool write (FILE * const file) const;      // false if fwrite/fputc/ferror fails
	ReadStatus read (FILE * const file);       // fixed records; ReadEof is clean EOF
	RowSize size () const { return _size; }    // payload bytes, not a TSV header
	// Bytes operator new/new[] request for this record: the Record object, a
	// fixed record's byte array, the TSV field-vector buffer, and each string
	// that is actually on the heap (capacity + 1). Bytes stored inside a
	// short string are already inside the field object and are not added
	// again. Allocator headers are not included. An all-NULL row still costs
	// the object and its field objects.
	size_t accountedBytes () const;
	// Every operator-new block this record still owns: the object, a fixed
	// payload, the field-vector buffer, and each long string. Short strings
	// are inside the field object and are not visited. The visitor is how a
	// measurement moves those blocks when ownership moves.
	void visitAllocations (void (* const visit) (void * pointer, void * arg),
			void * const arg) const;
	// Heap bytes of one column, using the same rule as accountedBytes().
	// A fixed record has only column 0. A null TSV column is zero.
	uint64_t columnHeap (int const column) const;
	// Bytes countProject and countMakeOutput charge for this row: the key
	// field objects, the heaps of those key columns only, and one short
	// count field. The count text is at most 20 digits.
	void countProjection (std::vector<int> const & keys, uint64_t & keyBytes,
			uint64_t & outputBytes) const;
	// How many times accountedBytes() has run. Load tests use this instead
	// of the wall clock.
	static uint64_t accountedCallCount ();
	static void resetAccountedCalls ();
	// How many times compareKeys() has run. Measurement paths without a
	// Witness or cache-verify observer expect this to match classified sort
	// comparison counts. Cache-verify and Witness calls are included here
	// and must be accounted separately.
	static uint64_t compareKeyCallCount ();
	static void resetCompareKeyCalls ();
	// Heap of a string constructed from exactly n characters.
	static uint64_t plannedStringHeap (size_t const n);
	// Upper bound for a TSV row whose field vector is reserved to exactly
	// `columns` and whose non-null strings are constructed from exactly
	// those lengths. A null column adds only its field object. This is the
	// size Scan reports before it builds that row. ~(uint64_t)0 means the
	// bound overflowed.
	static uint64_t plannedTsvBytes (size_t const columns, size_t const * const lengths,
			unsigned char const * const nulls);
	bool isTsv () const { return _tsv; }
	byte const * fixedBytes () const { return _data; }
	byte * fixedData () { return _data; }
	std::vector<TsvField> const & tsvFields () const { return _fields; }
	int columns () const;
	Record * clone () const;
	void encode (std::string & out) const;     // full row, including nulls and lengths
	// Same bytes as encode(), folded into two hashes. Does not build that string.
	void fingerprint (uint64_t & hash1, uint64_t & hash2) const;
	// Same encoding as fingerprint(), limited to [begin, begin + count),
	// with `side` mixed before that encoding. A join witness hashes the
	// left columns and the right columns of one output row without copying
	// them into two records. 'L' and 'R' are the join side tags. Sort,
	// DISTINCT, and COUNT use fingerprint() and do not pass a side.
	void fingerprintRange (int const begin, int const count,
			uint64_t & hash1, uint64_t & hash2, unsigned char const side) const;
	// Hash of a TSV row of `columns` NULL fields. Same bytes as
	// fingerprintRange on that placeholder, including `side`, without
	// retaining the row.
	static void fingerprintNulls (int const columns,
			uint64_t & hash1, uint64_t & hash2, unsigned char const side);
	void setFieldText (int const column, char const * const text);

	// Test hook. 0 disarms it. Summary and clone throw bad_alloc before
	// they allocate, so a caller can prove the record it already holds is freed.
	static int const AllocFailNone = 0;
	static int const AllocFailSummary = 1;
	static int const AllocFailClone = 2;
	static void armAllocFail (int const site);
	static void failArmedAlloc (int const site);

	static int liveCount ();
	static size_t payloadAllocationCount ();   // fixed new byte[size] only

private:
	Record (Record const &);
	Record & operator = (Record const &);

	int compareFixed (Record const & other) const;
	int compareField (int const column, Record const & other) const;
	template <typename Sink>
	void feedEncoded (Sink & sink) const;

	RowSize _size;
	byte * const _data;                        // NULL for a TSV row
	bool const _tsv;
	std::vector<TsvField> _fields;
}; // class Record
