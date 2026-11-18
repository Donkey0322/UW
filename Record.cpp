#include <string.h>

#include "Record.h"

Record::Record (RowSize const size)
	: _size (size), _data (new byte [size])
{
	TRACE (false);
} // Record::Record

Record::~Record ()
{
	TRACE (false);
	delete [] _data;
} // Record::~Record

void Record::fillRandom ()
{
	for (RowSize i = 0;  i < _size;  ++ i)
		_data [i] = (byte) ('a' + Random (26));  // random letter a-z
} // Record::fillRandom

int Record::compare (Record const & other) const
{
	return memcmp (_data, other._data, _size);
} // Record::compare

void Record::write (FILE * const file) const
{
	fwrite (_data, 1, _size, file);
	fputc ('\n', file);
} // Record::write

bool Record::read (FILE * const file)
{
	// take the next _size characters, skipping line breaks,
	// so a file written by write () reads back as the same records
	for (RowSize i = 0;  i < _size;  )
	{
		int const c = fgetc (file);
		if (c == EOF)  return false;
		if (c == '\n'  ||  c == '\r')  continue;
		_data [i ++] = (byte) c;
	}
	return true;
} // Record::read
