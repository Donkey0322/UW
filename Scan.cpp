#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

#include "Scan.h"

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
	_plan (plan), _count (0), _input (NULL), _line (0)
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
	if (_input != NULL)  fclose (_input);
	traceprintf ("produced %lu rows\n", (unsigned long) _count);
} // ScanIterator::~ScanIterator

Record * ScanIterator::next ()
{
	TRACE (false);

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
