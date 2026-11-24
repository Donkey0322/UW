#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <utility>

#include <new>

#include "Scan.h"

// Same hook Sort.cpp defines. Phase 4 marks this iterator object so a
// measurement can exclude it without a fixed size subtraction.
extern "C" void (* cs764_alloc_phase_hook) (int);

static void noteOperatorPhase (int const phase)
{
	if (cs764_alloc_phase_hook != NULL)
		cs764_alloc_phase_hook (phase);
} // noteOperatorPhase

void * ScanIterator::operator new (size_t const bytes)
{
	noteOperatorPhase (4);
	try
	{
		void * const pointer = ::operator new (bytes);
		noteOperatorPhase (0);
		return pointer;
	}
	catch (...)
	{
		noteOperatorPhase (0);
		throw;
	}
} // ScanIterator::operator new

void ScanIterator::operator delete (void * const pointer) noexcept
{
	::operator delete (pointer);
} // ScanIterator::operator delete

static bool isRegularFile (char const * const path)
{
	struct stat st;
	if (stat (path, & st) != 0)
		return false;
	return S_ISREG (st.st_mode) != 0;
} // isRegularFile

static PlanError inputError (char const * const path)
{
	char message [768];
	char const * const prefix = "cannot read input file ";
	size_t i = 0;
	for (;  prefix [i] != '\0'  &&  i + 1 < sizeof message;  ++ i)
		message [i] = prefix [i];
	if (path != NULL)
	{
		for (size_t j = 0;  path [j] != '\0'  &&  i + 1 < sizeof message;  ++ j, ++ i)
			message [i] = path [j];
	}
	message [i] = '\0';
	return PlanError (message);
} // inputError

static PlanError tsvError (char const * const detail)
{
	char message [768];
	char const * const prefix = "tsv format error: ";
	size_t i = 0;
	for (;  prefix [i] != '\0'  &&  i + 1 < sizeof message;  ++ i)
		message [i] = prefix [i];
	if (detail != NULL)
	{
		for (size_t j = 0;  detail [j] != '\0'  &&  i + 1 < sizeof message;  ++ j, ++ i)
			message [i] = detail [j];
	}
	message [i] = '\0';
	return PlanError (message);
} // tsvError

// One physical line. CR, LF and CRLF all end the line and are not part of it.
// false with error==false is a clean end of file. false with error==true is ferror.
static bool readLine (FILE * const file, std::string & line, bool & error)
{
	line.clear ();
	error = false;
	bool any = false;
	for (;;)
	{
		int const c = fgetc (file);
		if (c == EOF)
		{
			if (ferror (file))
			{
				error = true;
				return false;
			}
			return any;
		}
		any = true;
		if (c == '\n')
			return true;
		if (c == '\r')
		{
			int const next = fgetc (file);
			if (next != '\n'  &&  next != EOF)
				ungetc (next, file);
			else if (next == EOF  &&  ferror (file))
			{
				error = true;
				return false;
			}
			return true;
		}
		line.push_back ((char) c);
	}
} // readLine

static bool splitFields (std::string const & line, std::vector<TsvField> & fields,
		bool const nulls, std::string & detail)
{
	fields.clear ();
	std::string text;
	for (size_t i = 0;  i <= line.size ();  ++ i)
	{
		bool const boundary = (i == line.size ())  ||  (line [i] == '\t');
		if ( ! boundary)
		{
			text.push_back (line [i]);
			continue;
		}
		TsvField field;
		field.null = false;
		if (text.empty ())
		{
			detail = "empty field";
			return false;
		}
		if (nulls  &&  text.size () == 2  &&  text [0] == '\\'  &&  text [1] == 'N')
			field.null = true;
		else
			field.text = text;
		fields.push_back (field);
		text.clear ();
	}
	if (fields.empty ())
	{
		detail = "empty line";
		return false;
	}
	return true;
} // splitFields

struct TsvMeasure
{
	bool any;
	bool ioError;
	bool format;
	bool columnMismatch;
	int found;
	uint64_t bytes;
	char detail [64];
}; // struct TsvMeasure

// Count the next data line without retaining it. CR, LF and CRLF end the line.
// Field lengths match the row Scan builds: \N is null, and each other field
// is a string constructed from exactly those characters.
static void measureTsvLine (FILE * const file, int const expect, TsvMeasure & out,
		uint64_t * const heaps, int const heapCap)
{
	out.any = false;
	out.ioError = false;
	out.format = false;
	out.columnMismatch = false;
	out.found = 0;
	out.bytes = 0;
	out.detail [0] = '\0';

	std::vector<size_t> lengths;
	std::vector<unsigned char> nulls;
	if (expect > 0)
	{
		lengths.reserve ((size_t) expect);
		nulls.reserve ((size_t) expect);
	}

	bool any = false;
	size_t fieldLen = 0;
	char first [2];
	first [0] = 0;
	first [1] = 0;
	int fields = 0;
	bool sawEmpty = false;

	for (;;)
	{
		int const c = fgetc (file);
		bool end = false;
		if (c == EOF)
		{
			if (ferror (file))
			{
				out.ioError = true;
				return;
			}
			if ( ! any)
				return;
			end = true;
		}
		else
		{
			any = true;
			if (c == '\n')
				end = true;
			else if (c == '\r')
			{
				int const next = fgetc (file);
				if (next != '\n'  &&  next != EOF)
					ungetc (next, file);
				else if (next == EOF  &&  ferror (file))
				{
					out.ioError = true;
					return;
				}
				end = true;
			}
		}
		if (end  ||  c == '\t')
		{
			if (fieldLen == 0)
			{
				sawEmpty = true;
				out.any = true;
				out.format = true;
				out.found = fields;
				snprintf (out.detail, sizeof out.detail, "empty field");
				return;
			}
			if (fields < expect)
			{
				bool const isNull = fieldLen == 2  &&  first [0] == '\\'  &&  first [1] == 'N';
				lengths.push_back (isNull ? 0 : fieldLen);
				nulls.push_back (isNull ? 1 : 0);
				if (heaps != NULL  &&  fields < heapCap)
					heaps [fields] = isNull ? 0 : Record::plannedStringHeap (fieldLen);
			}
			++ fields;
			fieldLen = 0;
			first [0] = 0;
			first [1] = 0;
			if (end)
				break;
			continue;
		}
		if (fieldLen < 2)
			first [fieldLen] = (char) c;
		if (fieldLen == ~(size_t) 0)
		{
			out.any = true;
			out.format = true;
			out.found = fields;
			snprintf (out.detail, sizeof out.detail, "field too long");
			return;
		}
		++ fieldLen;
	}

	out.any = true;
	out.found = fields;
	if (sawEmpty)
		return;
	if (fields != expect)
	{
		out.format = true;
		out.columnMismatch = true;
		return;
	}
	out.bytes = Record::plannedTsvBytes ((size_t) fields,
			lengths.empty () ? NULL : & lengths [0],
			nulls.empty () ? NULL : & nulls [0]);
} // measureTsvLine

static int readHeader (char const * const path)
{
	if (path == NULL  ||  path [0] == '\0'  ||  ! isRegularFile (path))
		throw inputError (path);
	FILE * const file = fopen (path, "r");
	if (file == NULL)
		throw inputError (path);

	std::string line;
	bool error = false;
	bool const got = readLine (file, line, error);
	fclose (file);
	if (error)
		throw inputError (path);
	if ( ! got)
		throw tsvError ("missing header");

	std::vector<TsvField> fields;
	std::string detail;
	// Header names are labels, not data. \N here is a name, not NULL.
	if ( ! splitFields (line, fields, false, detail))
		throw tsvError (detail.c_str ());
	return (int) fields.size ();
} // readHeader

ScanPlan::ScanPlan (RowCount const count, RowSize const size,
		char const * const inputPath)
	: _kind (inputPath == NULL ? ScanGenerate : ScanFixed),
	  _count (count), _size (size),
	  _path (inputPath == NULL ? "" : inputPath),
	  _columns (1)
{
	TRACE (false);
} // ScanPlan::ScanPlan

ScanPlan::ScanPlan (char const * const path)
	: _kind (ScanTsv), _count (0), _size (0),
	  _path (path == NULL ? "" : path),
	  _columns (readHeader (path))
{
	TRACE (false);
} // ScanPlan::ScanPlan

ScanPlan::~ScanPlan ()
{
	TRACE (false);
} // ScanPlan::~ScanPlan

int ScanPlan::columnCount () const
{
	return _columns;
} // ScanPlan::columnCount

Iterator * ScanPlan::init () const
{
	TRACE (false);
	return new ScanIterator (this);
} // ScanPlan::init

ScanIterator::ScanIterator (ScanPlan const * const plan) :
	_plan (plan), _count (0), _input (NULL), _line (0),
	_pending (NULL), _eof (false), _sized (false), _sizedBytes (0), _sizedPos (-1),
	_previewCount (0)
{
	TRACE (false);
	if (_plan->_kind == ScanGenerate)
		return;

	if ( ! isRegularFile (_plan->_path.c_str ()))
		throw inputError (_plan->_path.c_str ());
	_input = fopen (_plan->_path.c_str (), "r");
	if (_input == NULL)
		throw inputError (_plan->_path.c_str ());

	if (_plan->_kind == ScanTsv)
	{
		std::string line;
		bool error = false;
		if ( ! readLine (_input, line, error)  ||  error)
		{
			fclose (_input);
			_input = NULL;
			if (error)
				throw inputError (_plan->_path.c_str ());
			throw tsvError ("missing header");
		}
		_line = 1;
	}
} // ScanIterator::ScanIterator

ScanIterator::~ScanIterator ()
{
	TRACE (false);
	delete _pending;
	_pending = NULL;
	if (_input != NULL)  fclose (_input);
	traceprintf ("produced %lu rows\n", (unsigned long) _count);
} // ScanIterator::~ScanIterator

void ScanIterator::forgetSized ()
{
	_sized = false;
	_sizedBytes = 0;
	_sizedPos = -1;
} // ScanIterator::forgetSized

Record * ScanIterator::buildTsv (std::string const & line)
{
	std::vector<TsvField> fields;
	if (_plan->_columns > 0)
		fields.reserve ((size_t) _plan->_columns);
	size_t start = 0;
	for (size_t i = 0;  i <= line.size ();  ++ i)
	{
		bool const boundary = (i == line.size ())  ||  (line [i] == '\t');
		if ( ! boundary)
			continue;
		size_t const len = i - start;
		if (len == 0)
		{
			char message [160];
			snprintf (message, sizeof message, "line %lu: empty field", _line);
			throw tsvError (message);
		}
		TsvField field;
		field.null = false;
		if (len == 2  &&  line [start] == '\\'  &&  line [start + 1] == 'N')
			field.null = true;
		else
			field.text = std::string (line.data () + start, len);
		fields.push_back (std::move (field));
		start = i + 1;
	}
	if ((int) fields.size () != _plan->_columns)
	{
		char message [160];
		snprintf (message, sizeof message, "line %lu: expected %d columns, found %d",
				_line, _plan->_columns, (int) fields.size ());
		throw tsvError (message);
	}
	return new Record (std::move (fields));
} // ScanIterator::buildTsv

void ScanIterator::rememberHeaps (Record const & row)
{
	int const columns = row.columns ();
	if (columns <= 0  ||  columns > kPreviewColumns)
	{
		_previewCount = 0;
		return;
	}
	_previewCount = columns;
	for (int i = 0;  i < columns;  ++ i)
		_previewHeaps [i] = row.columnHeap (i);
} // ScanIterator::rememberHeaps

int ScanIterator::exposedHeaps () const
{
	// Test hook. A source that does not publish column heaps still reports
	// the row size. The sort must not refuse a partial key on that bound.
	char const * const flag = getenv ("CS764_NO_COLUMN_HEAPS");
	if (flag != NULL  &&  flag [0] != '\0'  &&  flag [0] != '0')
		return 0;
	return _previewCount;
} // ScanIterator::exposedHeaps

bool ScanIterator::measureCountProjection (int const * const keys, int const keyCount,
		uint64_t & keyBytes, uint64_t & outputBytes)
{
	keyBytes = ~(uint64_t) 0;
	outputBytes = ~(uint64_t) 0;
	if (_plan->_kind != ScanTsv  ||  _eof  ||  _input == NULL)
		return false;
	// Retain the row in this scan. It is not the sort's record until next().
	if (_pending == NULL)
	{
		InputPeek const held = peekTsv (~(uint64_t) 0);
		if (held.kind != InputPeekKnown  ||  _pending == NULL)
			return false;
	}
	std::vector<int> index;
	if (keyCount > 0)
	{
		if (keys == NULL)
			return false;
		index.assign (keys, keys + keyCount);
	}
	_pending->countProjection (index, keyBytes, outputBytes);
	return keyBytes != ~(uint64_t) 0;
} // ScanIterator::measureCountProjection

InputPeek ScanIterator::knownRow (uint64_t const bytes, bool const tsv)
{
	InputPeek peek = InputPeek::known (bytes);
	int const count = exposedHeaps ();
	if (count > 0)
		peek.noteColumns (_previewHeaps, count, tsv);
	return peek;
} // ScanIterator::knownRow

InputPeek ScanIterator::peekTsv (uint64_t const room)
{
	if (_pending != NULL)
	{
		rememberHeaps (* _pending);
		return knownRow ((uint64_t) _pending->accountedBytes (), true);
	}
	if (_eof)
		return InputPeek::eof ();
	if (_input == NULL)
		return InputPeek::eof ();

	if ( ! _sized)
	{
		long const pos = ftell (_input);
		if (pos < 0)
			return InputPeek::unknown ();
		TsvMeasure measured;
		measureTsvLine (_input, _plan->_columns, measured, _previewHeaps, kPreviewColumns);
		if (_plan->_columns > 0  &&  _plan->_columns <= kPreviewColumns)
			_previewCount = _plan->_columns;
		else
			_previewCount = 0;
		if (measured.ioError)
			throw inputError (_plan->_path.c_str ());
		if ( ! measured.any)
		{
			_eof = true;
			return InputPeek::eof ();
		}
		if (measured.format)
		{
			++ _line;
			char message [160];
			if (measured.columnMismatch)
				snprintf (message, sizeof message, "line %lu: expected %d columns, found %d",
						_line, _plan->_columns, measured.found);
			else
				snprintf (message, sizeof message, "line %lu: %s", _line, measured.detail);
			throw tsvError (message);
		}
		if (fseek (_input, pos, SEEK_SET) != 0)
			throw inputError (_plan->_path.c_str ());
		_sized = true;
		_sizedPos = pos;
		_sizedBytes = measured.bytes;
	}

	// The size is known either way. Retain the row only when it fits in the
	// room the sort can charge. A larger row stays on disk until the batch
	// has been spilled and a later peek offers more room.
	if (_sizedBytes > room)
		return knownRow (_sizedBytes, true);

	long const pos = _sizedPos;
	forgetSized ();
	std::string line;
	bool error = false;
	if ( ! readLine (_input, line, error))
	{
		std::string trash;
		line.swap (trash);
		if (error)
			throw inputError (_plan->_path.c_str ());
		_eof = true;
		return InputPeek::eof ();
	}
	++ _line;
	Record * row = NULL;
	try
	{
		row = buildTsv (line);
	}
	catch (...)
	{
		std::string trash;
		line.swap (trash);
		throw;
	}
	{
		std::string trash;
		line.swap (trash);
	}
	uint64_t const actual = (uint64_t) row->accountedBytes ();
	if (actual > room)
	{
		rememberHeaps (* row);
		delete row;
		-- _line;
		if (fseek (_input, pos, SEEK_SET) != 0)
			throw inputError (_plan->_path.c_str ());
		_sized = true;
		_sizedPos = pos;
		_sizedBytes = actual;
		return knownRow (actual, true);
	}
	_pending = row;
	rememberHeaps (* row);
	return knownRow (actual, true);
} // ScanIterator::peekTsv

InputPeek ScanIterator::peekNext (uint64_t const room)
{
	if (_plan->_kind != ScanTsv)
	{
		if (_count >= _plan->_count)
			return InputPeek::eof ();
		uint64_t const bytes = (uint64_t) sizeof (Record) + (uint64_t) _plan->_size;
		_previewHeaps [0] = Record::plannedStringHeap (_plan->_size);
		_previewCount = 1;
		return knownRow (bytes, false);
	}
	return peekTsv (room);
} // ScanIterator::peekNext

static RowPreview previewOf (uint64_t const bytes, uint64_t const * const heaps,
		int const columns, bool const tsv)
{
	RowPreview row;
	row.bytes = bytes;
	row.columnHeap = columns > 0 ? heaps : NULL;
	row.columns = columns > 0 ? columns : 0;
	row.heapsKnown = columns > 0;
	row.layoutKnown = columns > 0;
	row.tsv = tsv;
	return row;
} // previewOf

bool ScanIterator::forEachRemainingSize (bool (* accept) (RowPreview const & row, void * arg),
		void * arg)
{
	if (accept == NULL)
		return false;
	if (_plan->_kind == ScanGenerate  ||  _plan->_kind == ScanFixed)
	{
		// File mode must not treat _count as the number of rows. next()
		// stops at that count, at a short file, or at a partial tail.
		if (_plan->_size == 0  &&  _plan->_kind == ScanFixed)
			return false;
		RowPreview row;
		row.bytes = (uint64_t) sizeof (Record) + (uint64_t) _plan->_size;
		row.columnHeap = NULL;
		row.columns = 0;
		row.heapsKnown = false;
		row.layoutKnown = true;
		row.tsv = false;
		if (_plan->_kind == ScanGenerate)
		{
			if (_count >= _plan->_count)
				return true;
			for (RowCount left = _plan->_count - _count;  left > 0;  -- left)
			{
				if ( ! accept (row, arg))
					break;
			}
			return true;
		}
		if (_input == NULL)
			return false;
		if (_count >= _plan->_count)
			return true;
		long const saved = ftell (_input);
		if (saved < 0)
			return false;
		RowCount budget = _plan->_count - _count;
		bool failed = false;
		try
		{
			while (budget > 0  &&  ! failed)
			{
				RowSize got = 0;
				while (got < _plan->_size)
				{
					int const c = fgetc (_input);
					if (c == EOF)
					{
						if (ferror (_input))
							failed = true;
						budget = 0;
						break;
					}
					if (c == '\n'  ||  c == '\r')
						continue;
					++ got;
				}
				if (failed  ||  got != _plan->_size)
					break;
				-- budget;
				if ( ! accept (row, arg))
					break;
			}
		}
		catch (...)
		{
			fseek (_input, saved, SEEK_SET);
			clearerr (_input);
			throw;
		}
		if (fseek (_input, saved, SEEK_SET) != 0)
		{
			clearerr (_input);
			throw inputError (_plan->_path.c_str ());
		}
		clearerr (_input);
		return ! failed;
	}
	if (_plan->_kind != ScanTsv  ||  _input == NULL)
		return false;
	if (_eof)
		return true;

	// The pending row is already parsed and the file sits after it. A sized
	// row is still at _sizedPos, and its bytes are known. Either way the
	// characters are not copied again. The position is restored before return.
	long const savedPos = ftell (_input);
	if (savedPos < 0)
		return false;
	bool const hadSized = _sized;
	uint64_t const sizedBytes = _sizedBytes;
	long const sizedPos = _sizedPos;
	int const savedCount = _previewCount;
	uint64_t savedHeaps [kPreviewColumns];
	if (savedCount > 0)
		memcpy (savedHeaps, _previewHeaps, (size_t) savedCount * sizeof (uint64_t));
	bool failed = false;
	try
	{
		bool go = true;
		if (_pending != NULL)
		{
			rememberHeaps (* _pending);
			go = accept (previewOf ((uint64_t) _pending->accountedBytes (),
					_previewHeaps, exposedHeaps (), true), arg);
		}
		else if (_sized)
		{
			if (savedCount > 0)
				memcpy (_previewHeaps, savedHeaps, (size_t) savedCount * sizeof (uint64_t));
			_previewCount = savedCount;
			go = accept (previewOf (_sizedBytes, _previewHeaps, exposedHeaps (), true), arg);
			if (go)
			{
				TsvMeasure skip;
				measureTsvLine (_input, _plan->_columns, skip, NULL, 0);
				if (skip.ioError)
					throw inputError (_plan->_path.c_str ());
				if ( ! skip.any  ||  skip.format)
					failed = true;
			}
		}
		while (go  &&  ! failed)
		{
			TsvMeasure measured;
			measureTsvLine (_input, _plan->_columns, measured, _previewHeaps, kPreviewColumns);
			if (measured.ioError)
				throw inputError (_plan->_path.c_str ());
			if ( ! measured.any)
				break;
			if (measured.format)
			{
				failed = true;
				break;
			}
			_previewCount = (_plan->_columns > 0  &&  _plan->_columns <= kPreviewColumns)
					? _plan->_columns : 0;
			go = accept (previewOf (measured.bytes, _previewHeaps, exposedHeaps (), true), arg);
		}
	}
	catch (...)
	{
		fseek (_input, savedPos, SEEK_SET);
		_sized = hadSized;
		_sizedBytes = sizedBytes;
		_sizedPos = sizedPos;
		_previewCount = savedCount;
		if (savedCount > 0)
			memcpy (_previewHeaps, savedHeaps, (size_t) savedCount * sizeof (uint64_t));
		throw;
	}
	if (fseek (_input, savedPos, SEEK_SET) != 0)
		throw inputError (_plan->_path.c_str ());
	_sized = hadSized;
	_sizedBytes = sizedBytes;
	_sizedPos = sizedPos;
	_previewCount = savedCount;
	if (savedCount > 0)
		memcpy (_previewHeaps, savedHeaps, (size_t) savedCount * sizeof (uint64_t));
	return ! failed;
} // ScanIterator::forEachRemainingSize

Record * ScanIterator::next ()
{
	TRACE (false);

	if (_plan->_kind == ScanTsv  &&  _pending != NULL)
	{
		Record * const row = _pending;
		_pending = NULL;
		++ _count;
		return row;
	}
	if (_plan->_kind == ScanTsv  &&  _eof)
		return NULL;
	if (_plan->_kind == ScanTsv)
		forgetSized ();

	if (_plan->_kind != ScanTsv  &&  _count >= _plan->_count)
		return NULL;

	if (_plan->_kind != ScanTsv)
	{
		Record * const row = new Record (_plan->_size);
		try
		{
			if (_input != NULL)
			{
				ReadStatus const status = row->read (_input);
				if (status == ReadError)
					throw inputError (_plan->_path.c_str ());
				if (status == ReadEof)
				{
					delete row;
					return NULL;
				}
			}
			else
				row->fillRandom ();
		}
		catch (...)
		{
			delete row;
			throw;
		}
		++ _count;
		return row;
	}

	std::string line;
	bool error = false;
	if ( ! readLine (_input, line, error))
	{
		if (error)
			throw inputError (_plan->_path.c_str ());
		return NULL;
	}
	++ _line;

	std::vector<TsvField> fields;
	std::string detail;
	if ( ! splitFields (line, fields, true, detail))
	{
		char message [160];
		snprintf (message, sizeof message, "line %lu: %s", _line, detail.c_str ());
		throw tsvError (message);
	}
	if ((int) fields.size () != _plan->_columns)
	{
		char message [160];
		snprintf (message, sizeof message, "line %lu: expected %d columns, found %d",
				_line, _plan->_columns, (int) fields.size ());
		throw tsvError (message);
	}

	Record * const row = new Record (fields);
	++ _count;
	return row;
} // ScanIterator::next
