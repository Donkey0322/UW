#include <string.h>

#include "RunStore.h"
#include <MemHierarchy.h>

static char const RUN_MAGIC [8] = { 'C', 'S', '7', '6', '4', 'R', 'U', 'N' };
static uint32_t const RUN_VERSION = 1;

static void writeError ()
{
	throw PlanError ("cannot write run");
} // writeError

static void readError ()
{
	throw PlanError ("cannot read run");
} // readError

static void corrupt ()
{
	throw PlanError ("corrupt run");
} // corrupt

static void truncated ()
{
	throw PlanError ("truncated run");
} // truncated

static void putBytes (FILE * const file, void const * const data, size_t const n,
		uint64_t & bytes)
{
	if (n == 0)
		return;
	if (fwrite (data, 1, n, file) != n)
		writeError ();
	bytes += (uint64_t) n;
} // putBytes

static void getBytes (FILE * const file, void * const data, size_t const n,
		uint64_t & bytes, bool const eofIsTruncation)
{
	if (n == 0)
		return;
	size_t const got = fread (data, 1, n, file);
	bytes += (uint64_t) got;
	if (got == n)
		return;
	if (ferror (file))
		readError ();
	if (eofIsTruncation  ||  got != 0)
		truncated ();
	truncated ();
} // getBytes

static void putU32 (FILE * const file, uint32_t const value, uint64_t & bytes)
{
	unsigned char raw [4];
	raw [0] = (unsigned char) (value & 0xff);
	raw [1] = (unsigned char) ((value >> 8) & 0xff);
	raw [2] = (unsigned char) ((value >> 16) & 0xff);
	raw [3] = (unsigned char) ((value >> 24) & 0xff);
	putBytes (file, raw, 4, bytes);
} // putU32

static void putU64 (FILE * const file, uint64_t const value, uint64_t & bytes)
{
	unsigned char raw [8];
	for (int i = 0;  i < 8;  ++ i)
		raw [i] = (unsigned char) ((value >> (8 * i)) & 0xff);
	putBytes (file, raw, 8, bytes);
} // putU64

static uint32_t getU32 (FILE * const file, uint64_t & bytes)
{
	unsigned char raw [4];
	getBytes (file, raw, 4, bytes, true);
	return (uint32_t) raw [0]
			| ((uint32_t) raw [1] << 8)
			| ((uint32_t) raw [2] << 16)
			| ((uint32_t) raw [3] << 24);
} // getU32

static uint64_t getU64 (FILE * const file, uint64_t & bytes)
{
	unsigned char raw [8];
	getBytes (file, raw, 8, bytes, true);
	uint64_t value = 0;
	for (int i = 0;  i < 8;  ++ i)
		value |= (uint64_t) raw [i] << (8 * i);
	return value;
} // getU64

static uint64_t pageBytes ()
{
	if (HDD_PAGE_SIZE == 0)
		throw PlanError ("HDD_PAGE_SIZE is zero");
	return (uint64_t) HDD_PAGE_SIZE;
} // pageBytes

uint64_t RunWriter::bufferBytes ()
{
	return pageBytes ();
} // RunWriter::bufferBytes

uint64_t RunReader::bufferBytes ()
{
	return pageBytes ();
} // RunReader::bufferBytes

RunWriter::RunWriter (char const * const path, bool const tsv,
		uint32_t const fixedSize, uint32_t const columns)
	: _file (NULL), _buffer (NULL), _bytes (0), _fwrite (0), _rows (0),
	  _tsv (tsv), _fixedSize (fixedSize), _columns (columns), _finished (false)
{
	if (path == NULL  ||  path [0] == '\0')
		writeError ();
	_buffer = new char [HDD_PAGE_SIZE];
	_file = fopen (path, "w+b");
	if (_file == NULL)
	{
		delete [] _buffer;
		_buffer = NULL;
		writeError ();
	}
	if (setvbuf (_file, _buffer, _IOFBF, (size_t) HDD_PAGE_SIZE) != 0)
	{
		fclose (_file);
		_file = NULL;
		delete [] _buffer;
		_buffer = NULL;
		writeError ();
	}

	try
	{
		putBytes (_file, RUN_MAGIC, 8, _bytes);
		putU32 (_file, RUN_VERSION, _bytes);
		putU32 (_file, _tsv ? 1u : 0u, _bytes);
		putU32 (_file, _fixedSize, _bytes);
		putU32 (_file, _columns, _bytes);
		putU64 (_file, 0, _bytes);
	}
	catch (...)
	{
		fclose (_file);
		_file = NULL;
		delete [] _buffer;
		_buffer = NULL;
		throw;
	}
} // RunWriter::RunWriter

RunWriter::~RunWriter ()
{
	if (_file != NULL)
	{
		fclose (_file);
		_file = NULL;
	}
	delete [] _buffer;
	_buffer = NULL;
} // RunWriter::~RunWriter

void RunWriter::write (Record const & row)
{
	if (_file == NULL  ||  _finished)
		writeError ();
	if (row.isTsv () != _tsv)
		corrupt ();
	if ( ! _tsv)
	{
		if ((uint32_t) row.size () != _fixedSize)
			corrupt ();
		putBytes (_file, row.fixedBytes (), (size_t) _fixedSize, _bytes);
		++ _rows;
		return;
	}

	if ((uint32_t) row.columns () != _columns)
		corrupt ();
	std::vector<TsvField> const & fields = row.tsvFields ();
	for (size_t i = 0;  i < fields.size ();  ++ i)
	{
		if (fields [i].null)
		{
			unsigned char const tag = 0;
			putBytes (_file, & tag, 1, _bytes);
			continue;
		}
		unsigned char const tag = 1;
		putBytes (_file, & tag, 1, _bytes);
		if (fields [i].text.size () > 0xffffffffu)
			corrupt ();
		putU32 (_file, (uint32_t) fields [i].text.size (), _bytes);
		putBytes (_file, fields [i].text.data (), fields [i].text.size (), _bytes);
	}
	++ _rows;
} // RunWriter::write

void RunWriter::finish ()
{
	if (_file == NULL  ||  _finished)
		writeError ();
	if (fflush (_file) != 0)
		writeError ();
	if (fseek (_file, 24, SEEK_SET) != 0)
		writeError ();
	_fwrite = _bytes;
	uint64_t ignored = 0;
	putU64 (_file, _rows, ignored);
	_fwrite += 8;
	if (fflush (_file) != 0)
		writeError ();
	if (fclose (_file) != 0)
	{
		_file = NULL;
		writeError ();
	}
	_file = NULL;
	_finished = true;
} // RunWriter::finish

RunReader::RunReader (char const * const path)
	: _file (NULL), _buffer (NULL), _bytes (0), _rows (0), _left (0),
	  _tsv (false), _fixedSize (0), _columns (0)
{
	if (path == NULL  ||  path [0] == '\0')
		readError ();
	_buffer = new char [HDD_PAGE_SIZE];
	_file = fopen (path, "rb");
	if (_file == NULL)
	{
		delete [] _buffer;
		_buffer = NULL;
		readError ();
	}
	if (setvbuf (_file, _buffer, _IOFBF, (size_t) HDD_PAGE_SIZE) != 0)
	{
		fclose (_file);
		_file = NULL;
		delete [] _buffer;
		_buffer = NULL;
		readError ();
	}

	try
	{
		char magic [8];
		getBytes (_file, magic, 8, _bytes, true);
		if (memcmp (magic, RUN_MAGIC, 8) != 0)
			corrupt ();
		uint32_t const version = getU32 (_file, _bytes);
		if (version != RUN_VERSION)
			corrupt ();
		uint32_t const kind = getU32 (_file, _bytes);
		if (kind != 0  &&  kind != 1)
			corrupt ();
		_tsv = kind == 1;
		_fixedSize = getU32 (_file, _bytes);
		_columns = getU32 (_file, _bytes);
		_rows = getU64 (_file, _bytes);
		_left = _rows;
		if ( ! _tsv  &&  _fixedSize == 0)
			corrupt ();
		if (_columns == 0)
			corrupt ();
	}
	catch (...)
	{
		fclose (_file);
		_file = NULL;
		delete [] _buffer;
		_buffer = NULL;
		throw;
	}
} // RunReader::RunReader

RunReader::~RunReader ()
{
	if (_file != NULL)
	{
		fclose (_file);
		_file = NULL;
	}
	delete [] _buffer;
	_buffer = NULL;
} // RunReader::~RunReader

Record * RunReader::next ()
{
	if (_file == NULL)
		return NULL;
	if (_left == 0)
	{
		unsigned char extra;
		size_t const got = fread (& extra, 1, 1, _file);
		_bytes += (uint64_t) got;
		if (ferror (_file))
			readError ();
		if (got != 0)
			corrupt ();
		fclose (_file);
		_file = NULL;
		return NULL;
	}

	if ( ! _tsv)
	{
		Record * const row = new Record ((RowSize) _fixedSize);
		size_t const got = fread (row->fixedData (), 1, (size_t) _fixedSize, _file);
		_bytes += (uint64_t) got;
		if (got != (size_t) _fixedSize)
		{
			delete row;
			if (ferror (_file))
				readError ();
			truncated ();
		}
		-- _left;
		return row;
	}

	std::vector<TsvField> fields;
	fields.resize (_columns);
	for (uint32_t c = 0;  c < _columns;  ++ c)
	{
		unsigned char tag = 0;
		size_t const got = fread (& tag, 1, 1, _file);
		_bytes += (uint64_t) got;
		if (got != 1)
		{
			if (ferror (_file))
				readError ();
			truncated ();
		}
		if (tag == 0)
		{
			fields [c].null = true;
			continue;
		}
		if (tag != 1)
			corrupt ();
		uint32_t const length = getU32 (_file, _bytes);
		if ((uint64_t) length > (uint64_t) MEMORY_SIZE)
			corrupt ();
		fields [c].null = false;
		fields [c].text.resize (length);
		if (length > 0)
		{
			size_t const body = fread (& fields [c].text [0], 1, length, _file);
			_bytes += (uint64_t) body;
			if (body != (size_t) length)
			{
				if (ferror (_file))
					readError ();
				truncated ();
			}
		}
	}
	-- _left;
	// Move the field buffer into the record. A copy would keep both the
	// decode vector and the record's vector alive at the same time.
	return new Record (std::move (fields));
} // RunReader::next
