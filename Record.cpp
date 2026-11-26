#include <new>
#include <string.h>

#include "Record.h"

static int g_allocFail = Record::AllocFailNone;

void Record::armAllocFail (int const site)
{
	g_allocFail = site;
} // Record::armAllocFail

void Record::failArmedAlloc (int const site)
{
	if (g_allocFail == site)
		throw std::bad_alloc ();
} // Record::failArmedAlloc

static int g_liveRecords = 0;
static size_t g_payloadAllocations = 0;

static size_t textBytes (std::vector<TsvField> const & fields)
{
	size_t bytes = 0;
	for (size_t i = 0;  i < fields.size ();  ++ i)
		if ( ! fields [i].null)
			bytes += fields [i].text.size ();
	return bytes;
} // textBytes

Record::Record (RowSize const size)
	: _size (size), _data (new byte [size]), _tsv (false)
{
	TRACE (false);
	// Counted only after new byte[size] succeeds. TSV rows do not use this
	// allocation; their text lives in std::string.
	++ g_payloadAllocations;
	++ g_liveRecords;
} // Record::Record

Record::Record (std::vector<TsvField> const & fields)
	: _size ((RowSize) textBytes (fields)), _data (NULL), _tsv (true), _fields (fields)
{
	TRACE (false);
	++ g_liveRecords;
} // Record::Record

Record::Record (std::vector<TsvField> && fields)
	: _size ((RowSize) textBytes (fields)), _data (NULL), _tsv (true),
	  _fields (std::move (fields))
{
	TRACE (false);
	++ g_liveRecords;
} // Record::Record

Record::~Record ()
{
	TRACE (false);
	delete [] _data;
	-- g_liveRecords;
} // Record::~Record

int Record::liveCount ()
{
	return g_liveRecords;
} // Record::liveCount

size_t Record::payloadAllocationCount ()
{
	return g_payloadAllocations;
} // Record::payloadAllocationCount

int Record::columns () const
{
	return _tsv ? (int) _fields.size () : 1;
} // Record::columns

static size_t stringHeapBytes (std::string const & text)
{
	// A short string keeps its bytes inside the string object. A long string
	// is one heap block of capacity()+1, the extra byte being the terminator
	// libc++ allocates.
	char const * const data = text.data ();
	char const * const object = reinterpret_cast <char const *> (& text);
	if (data >= object  &&  data < object + sizeof text)
		return 0;
	return text.capacity () + 1;
} // stringHeapBytes

// libc++ alternate little-endian layout. A string constructed from exactly n
// characters (not assign() onto a short string, which grows) uses this heap
// size. n < 23 stays inside the string object. Scan builds fields the same way.
static uint64_t stringHeapForLength (size_t const n)
{
	return Record::plannedStringHeap (n);
} // stringHeapForLength

uint64_t Record::plannedTsvBytes (size_t const columns, size_t const * const lengths,
		unsigned char const * const nulls)
{
	uint64_t bytes = (uint64_t) sizeof (Record);
	if (columns > (~(uint64_t) 0) / (uint64_t) sizeof (TsvField))
		return ~(uint64_t) 0;
	bytes += (uint64_t) columns * (uint64_t) sizeof (TsvField);
	if (lengths == NULL)
		return bytes;
	for (size_t i = 0;  i < columns;  ++ i)
	{
		if (nulls != NULL  &&  nulls [i] != 0)
			continue;
		uint64_t const heap = stringHeapForLength (lengths [i]);
		if (heap > ~(uint64_t) 0 - bytes)
			return ~(uint64_t) 0;
		bytes += heap;
	}
	return bytes;
} // Record::plannedTsvBytes

static uint64_t g_accountedCalls = 0;
static uint64_t g_compareKeyCalls = 0;

uint64_t Record::accountedCallCount ()
{
	return g_accountedCalls;
} // Record::accountedCallCount

void Record::resetAccountedCalls ()
{
	g_accountedCalls = 0;
} // Record::resetAccountedCalls

uint64_t Record::compareKeyCallCount ()
{
	return g_compareKeyCalls;
} // Record::compareKeyCallCount

void Record::resetCompareKeyCalls ()
{
	g_compareKeyCalls = 0;
} // Record::resetCompareKeyCalls

uint64_t Record::plannedStringHeap (size_t const n)
{
	size_t const minCap = 23;
	if (n < minCap)
		return 0;
	if (n > ~(size_t) 0 - 8)
		return ~(uint64_t) 0;
	size_t const boundary = 8;
	size_t guess = (n + 1 + (boundary - 1)) & ~(size_t) (boundary - 1);
	if (guess == 0)
		return ~(uint64_t) 0;
	guess -= 1;
	if (guess == minCap)
		guess += 1;
	if (guess == ~(size_t) 0)
		return ~(uint64_t) 0;
	return (uint64_t) guess + 1;
} // Record::plannedStringHeap

uint64_t Record::columnHeap (int const column) const
{
	if ( ! _tsv)
		return column == 0 ? plannedStringHeap (_size) : 0;
	if (column < 0  ||  (size_t) column >= _fields.size ())
		return 0;
	if (_fields [(size_t) column].null)
		return 0;
	return stringHeapBytes (_fields [(size_t) column].text);
} // Record::columnHeap

void Record::countProjection (std::vector<int> const & keys, uint64_t & keyBytes,
		uint64_t & outputBytes) const
{
	uint64_t const field = (uint64_t) sizeof (TsvField);
	keyBytes = ~(uint64_t) 0;
	outputBytes = ~(uint64_t) 0;
	if ( ! _tsv)
	{
		size_t const width = _size;
		keyBytes = plannedTsvBytes (1, & width, NULL);
		if (keyBytes > ~(uint64_t) 0 - field)
			return;
		outputBytes = keyBytes + field;
		return;
	}
	if (keys.size () > ~(uint64_t) 0 / field)
		return;
	uint64_t heap = 0;
	for (size_t i = 0;  i < keys.size ();  ++ i)
	{
		uint64_t const column = columnHeap (keys [i]);
		if (column > ~(uint64_t) 0 - heap)
			return;
		heap += column;
	}
	uint64_t const objects = (uint64_t) sizeof (Record) + (uint64_t) keys.size () * field;
	if (heap > ~(uint64_t) 0 - objects)
		return;
	keyBytes = objects + heap;
	if (keyBytes > ~(uint64_t) 0 - field)
		return;
	outputBytes = keyBytes + field;
} // Record::countProjection

size_t Record::accountedBytes () const
{
	++ g_accountedCalls;
	size_t bytes = sizeof (Record);
	if ( ! _tsv)
		return bytes + (size_t) _size;

	// The vector object sits inside Record. Its heap buffer does not.
	bytes += _fields.capacity () * sizeof (TsvField);
	for (size_t i = 0;  i < _fields.size ();  ++ i)
		bytes += stringHeapBytes (_fields [i].text);
	return bytes;
} // Record::accountedBytes

void Record::visitAllocations (void (* const visit) (void * pointer, void * arg),
		void * const arg) const
{
	if (visit == NULL)
		return;
	visit (const_cast <Record *> (this), arg);
	if (_data != NULL)
		visit (_data, arg);
	if ( ! _tsv)
		return;
	if (_fields.capacity () > 0  &&  _fields.data () != NULL)
		visit (const_cast <TsvField *> (_fields.data ()), arg);
	for (size_t i = 0;  i < _fields.size ();  ++ i)
	{
		// NULL controls the logical value, not std::string's ownership.
		// Direct Records may retain a heap even in a NULL payload field.
		std::string const & text = _fields [i].text;
		char const * const data = text.data ();
		char const * const object = reinterpret_cast <char const *> (& text);
		if (data >= object  &&  data < object + sizeof text)
			continue;
		visit (const_cast <char *> (data), arg);
	}
} // Record::visitAllocations

Record * Record::clone () const
{
	failArmedAlloc (AllocFailClone);
	if ( ! _tsv)
	{
		Record * const copy = new Record (_size);
		if (_size > 0)
			memcpy (copy->_data, _data, _size);
		return copy;
	}
	return new Record (_fields);
} // Record::clone

void Record::fillRandom ()
{
	if (_tsv  ||  _data == NULL)
		throw PlanError ("fillRandom requires a fixed-length record");
	for (RowSize i = 0;  i < _size;  ++ i)
		_data [i] = (byte) ('a' + Random (26));
} // Record::fillRandom

int Record::compareFixed (Record const & other) const
{
	// Same width is the phase-1 case: memcmp of exactly that many bytes.
	if (_size == other._size)
		return memcmp (_data, other._data, _size);
	size_t const n = _size < other._size ? _size : other._size;
	int const cmp = memcmp (_data, other._data, n);
	if (cmp != 0)
		return cmp;
	if (_size < other._size)
		return -1;
	return 1;
} // Record::compareFixed

int Record::compareField (int const column, Record const & other) const
{
	if (_tsv != other._tsv)
		throw PlanError ("cannot compare fixed-length and TSV records");

	if ( ! _tsv)
	{
		if (column != 0)
			throw PlanError ("invalid sort key");
		return compareFixed (other);
	}

	if (column < 0  ||  (size_t) column >= _fields.size ()
			||  (size_t) column >= other._fields.size ())
		throw PlanError ("invalid sort key");

	TsvField const & left = _fields [(size_t) column];
	TsvField const & right = other._fields [(size_t) column];
	// NULL sorts before every string, including another look at later keys
	// only when both sides are NULL.
	if (left.null  ||  right.null)
	{
		if (left.null  &&  right.null)
			return 0;
		return left.null ? -1 : 1;
	}

	size_t const n = left.text.size () < right.text.size ()
			? left.text.size () : right.text.size ();
	int const cmp = n == 0 ? 0 : memcmp (left.text.data (), right.text.data (), n);
	if (cmp != 0)
		return cmp;
	if (left.text.size () < right.text.size ())
		return -1;
	if (left.text.size () > right.text.size ())
		return 1;
	return 0;
} // Record::compareField

int Record::compareKeys (Record const & other, std::vector<int> const * const keys,
		uint64_t * const fieldsCompared) const
{
	++ g_compareKeyCalls;
	if (keys == NULL  ||  keys->empty ())
	{
		if ( ! _tsv)
		{
			if (fieldsCompared != NULL)
				++ * fieldsCompared;
			return compareFixed (other);
		}
		for (int column = 0;  column < columns ();  ++ column)
		{
			if (fieldsCompared != NULL)
				++ * fieldsCompared;
			int const cmp = compareField (column, other);
			if (cmp != 0)
				return cmp;
		}
		return 0;
	}

	for (size_t i = 0;  i < keys->size ();  ++ i)
	{
		if (fieldsCompared != NULL)
			++ * fieldsCompared;
		int const cmp = compareField ((* keys) [i], other);
		if (cmp != 0)
			return cmp;
	}
	return 0;
} // Record::compareKeys

int Record::compare (Record const & other) const
{
	return compareKeys (other, NULL, NULL);
} // Record::compare

static void columnView (Record const & row, int const column, bool & isNull,
		char const * & data, size_t & size)
{
	if ( ! row.isTsv ())
	{
		if (column != 0)
			throw PlanError ("invalid sort key");
		isNull = false;
		data = (char const *) row.fixedBytes ();
		size = (size_t) row.size ();
		return;
	}
	if (column < 0  ||  (size_t) column >= row.tsvFields ().size ())
		throw PlanError ("invalid sort key");
	TsvField const & field = row.tsvFields () [(size_t) column];
	isNull = field.null;
	data = field.null ? NULL : field.text.data ();
	size = field.null ? 0 : field.text.size ();
} // columnView

int Record::compareColumn (int const column, Record const & other,
		int const otherColumn) const
{
	bool leftNull = false;
	bool rightNull = false;
	char const * leftData = NULL;
	char const * rightData = NULL;
	size_t leftSize = 0;
	size_t rightSize = 0;
	columnView (* this, column, leftNull, leftData, leftSize);
	columnView (other, otherColumn, rightNull, rightData, rightSize);
	if (leftNull  ||  rightNull)
	{
		if (leftNull  &&  rightNull)
			return 0;
		return leftNull ? -1 : 1;
	}
	size_t const n = leftSize < rightSize ? leftSize : rightSize;
	int const cmp = n == 0 ? 0 : memcmp (leftData, rightData, n);
	if (cmp != 0)
		return cmp;
	if (leftSize < rightSize)
		return -1;
	if (leftSize > rightSize)
		return 1;
	return 0;
} // Record::compareColumn

void Record::setFieldText (int const column, char const * const text)
{
	if ( ! _tsv  ||  column < 0  ||  (size_t) column >= _fields.size ())
		throw PlanError ("invalid sort key");
	_fields [(size_t) column].null = false;
	_fields [(size_t) column].text = (text != NULL) ? text : "";
	_size = (RowSize) textBytes (_fields);
} // Record::setFieldText

// Kind, column count, then each column's tag, length and bytes.
// NULL is a tag of its own, so it is not the empty string. A length
// before the bytes keeps "ab|c" distinct from "a|bc". The same sequence
// is what encode() stores and what fingerprint() hashes.
template <typename Sink>
void Record::feedEncoded (Sink & sink) const
{
	if ( ! _tsv)
	{
		sink.byte ('F');
		sink.u32 (_size);
		if (_size > 0)
			sink.bytes (_data, (size_t) _size);
		return;
	}

	sink.byte ('T');
	sink.u32 ((uint32_t) _fields.size ());
	for (size_t i = 0;  i < _fields.size ();  ++ i)
	{
		if (_fields [i].null)
		{
			sink.byte ('N');
			continue;
		}
		sink.byte ('S');
		sink.u32 ((uint32_t) _fields [i].text.size ());
		if ( ! _fields [i].text.empty ())
			sink.bytes (_fields [i].text.data (), _fields [i].text.size ());
	}
} // Record::feedEncoded

namespace
{

struct EncodeString
{
	std::string & out;
	void byte (unsigned char const value)
	{
		out.push_back ((char) value);
	}
	void bytes (void const * const data, size_t const size)
	{
		out.append ((char const *) data, size);
	}
	void u32 (uint32_t const value)
	{
		for (int shift = 0;  shift < 32;  shift += 8)
			byte ((unsigned char) ((value >> shift) & 0xff));
	}
}; // struct EncodeString

struct EncodeHash
{
	uint64_t first;
	uint64_t second;
	EncodeHash ()
		: first (14695981039346656037ull), second (0x6c62272e07bb0142ull) {}
	void byte (unsigned char const value)
	{
		first ^= (uint64_t) value;
		first *= 1099511628211ull;
		second ^= (uint64_t) value;
		second *= 0xC6A4A7935BD1E995ull;
	}
	void bytes (void const * const data, size_t const size)
	{
		unsigned char const * const raw = (unsigned char const *) data;
		for (size_t i = 0;  i < size;  ++ i)
			byte (raw [i]);
	}
	void u32 (uint32_t const value)
	{
		for (int shift = 0;  shift < 32;  shift += 8)
			byte ((unsigned char) ((value >> shift) & 0xff));
	}
}; // struct EncodeHash

} // namespace

void Record::encode (std::string & out) const
{
	out.clear ();
	EncodeString sink = { out };
	feedEncoded (sink);
} // Record::encode

void Record::fingerprint (uint64_t & hash1, uint64_t & hash2) const
{
	EncodeHash sink;
	feedEncoded (sink);
	hash1 = sink.first;
	hash2 = sink.second;
} // Record::fingerprint

void Record::fingerprintRange (int const begin, int const count,
		uint64_t & hash1, uint64_t & hash2, unsigned char const side) const
{
	if ( ! _tsv  ||  begin < 0  ||  count < 0
			||  (size_t) begin + (size_t) count > _fields.size ())
		throw PlanError ("invalid join schema");
	EncodeHash sink;
	// The side byte is part of the hash, not a factor applied afterwards.
	// A later multiply would stay commutative across a left/right swap.
	sink.byte (side);
	sink.byte ('T');
	sink.u32 ((uint32_t) count);
	for (int i = 0;  i < count;  ++ i)
	{
		TsvField const & field = _fields [(size_t) begin + (size_t) i];
		if (field.null)
		{
			sink.byte ('N');
			continue;
		}
		sink.byte ('S');
		sink.u32 ((uint32_t) field.text.size ());
		if ( ! field.text.empty ())
			sink.bytes (field.text.data (), field.text.size ());
	}
	hash1 = sink.first;
	hash2 = sink.second;
} // Record::fingerprintRange

void Record::fingerprintNulls (int const columns, uint64_t & hash1, uint64_t & hash2,
		unsigned char const side)
{
	if (columns < 0)
		throw PlanError ("invalid join schema");
	EncodeHash sink;
	sink.byte (side);
	sink.byte ('T');
	sink.u32 ((uint32_t) columns);
	for (int i = 0;  i < columns;  ++ i)
		sink.byte ('N');
	hash1 = sink.first;
	hash2 = sink.second;
} // Record::fingerprintNulls

static bool writeAll (FILE * const file, void const * const data, size_t const size)
{
	if (size == 0)
		return true;
	return fwrite (data, 1, size, file) == size;
} // writeAll

bool Record::write (FILE * const file) const
{
	if (file == NULL)
		return false;

	if ( ! _tsv)
	{
		if ( ! writeAll (file, _data, (size_t) _size))
			return false;
		if (fputc ('\n', file) == EOF)
			return false;
		if (ferror (file))
			return false;
		return true;
	}

	for (size_t i = 0;  i < _fields.size ();  ++ i)
	{
		if (i > 0  &&  fputc ('\t', file) == EOF)
			return false;
		if (_fields [i].null)
		{
			if ( ! writeAll (file, "\\N", 2))
				return false;
		}
		else if ( ! writeAll (file, _fields [i].text.data (), _fields [i].text.size ()))
			return false;
	}
	if (fputc ('\n', file) == EOF)
		return false;
	if (ferror (file))
		return false;
	return true;
} // Record::write

ReadStatus Record::read (FILE * const file)
{
	// Fixed-length reader. TSV rows are parsed by Scan and never come here.
	// A clean EOF, including a short trailing fragment, is ReadEof.
	// ferror is a failed read and must not be treated as end of file.
	if (_tsv  ||  _data == NULL)
		return ReadError;
	if (file == NULL)
		return ReadError;

	for (RowSize i = 0;  i < _size;  )
	{
		int const c = fgetc (file);
		if (c == EOF)
			return ferror (file) ? ReadError : ReadEof;
		if (c == '\n'  ||  c == '\r')  continue;
		_data [i ++] = (byte) c;
	}
	if (ferror (file))
		return ReadError;
	return ReadOk;
} // Record::read
