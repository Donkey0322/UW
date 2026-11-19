#include <string.h>

#include "Record.h"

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

static void appendU32 (std::string & out, uint32_t const value)
{
	for (int shift = 0;  shift < 32;  shift += 8)
		out.push_back ((char) ((value >> shift) & 0xff));
} // appendU32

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

Record * Record::clone () const
{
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

void Record::setFieldText (int const column, char const * const text)
{
	if ( ! _tsv  ||  column < 0  ||  (size_t) column >= _fields.size ())
		throw PlanError ("invalid sort key");
	_fields [(size_t) column].null = false;
	_fields [(size_t) column].text = (text != NULL) ? text : "";
	_size = (RowSize) textBytes (_fields);
} // Record::setFieldText

void Record::encode (std::string & out) const
{
	out.clear ();
	if ( ! _tsv)
	{
		out.push_back ('F');
		appendU32 (out, _size);
		if (_size > 0)
			out.append ((char const *) _data, _size);
		return;
	}

	// Kind, column count, then each column's tag, length and bytes.
	// NULL is a tag of its own, so it is not the empty string. A length
	// before the bytes keeps "ab|c" distinct from "a|bc".
	out.push_back ('T');
	appendU32 (out, (uint32_t) _fields.size ());
	for (size_t i = 0;  i < _fields.size ();  ++ i)
	{
		if (_fields [i].null)
		{
			out.push_back ('N');
			continue;
		}
		out.push_back ('S');
		appendU32 (out, (uint32_t) _fields [i].text.size ());
		out.append (_fields [i].text);
	}
} // Record::encode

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
