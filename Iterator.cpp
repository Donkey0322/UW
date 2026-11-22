#include "Iterator.h"

Plan::Plan ()
{
	TRACE (false);
} // Plan::Plan

Plan::~Plan ()
{
	TRACE (false);
} // Plan::~Plan

int Plan::columnCount () const
{
	return -1;
} // Plan::columnCount

Iterator::Iterator () : _count (0)
{
	TRACE (false);
} // Iterator::Iterator

Iterator::~Iterator ()
{
	TRACE (false);
} // Iterator::~Iterator

InputPeek Iterator::peekNext (uint64_t const room)
{
	(void) room;
	return InputPeek::unknown ();
} // Iterator::peekNext

bool Iterator::forEachRemainingSize (bool (* accept) (RowPreview const & row, void * arg),
		void * arg)
{
	(void) accept;
	(void) arg;
	return false;
} // Iterator::forEachRemainingSize

bool Iterator::measureCountProjection (int const * const keys, int const keyCount,
		uint64_t & keyBytes, uint64_t & outputBytes)
{
	(void) keys;
	(void) keyCount;
	(void) keyBytes;
	(void) outputBytes;
	return false;
} // Iterator::measureCountProjection

void Iterator::commit ()
{
} // Iterator::commit

void Iterator::run ()
{
	TRACE (false);

	for (Record * row;  (row = next ()) != NULL;  ++ _count)
		delete row;  // the final consumer releases every record

	// next () already flushed when it returned NULL. commit () repeats that
	// check and is a no-op after a successful close. Destructors only release
	// resources.
	commit ();

	traceprintf ("entire plan produced %lu rows\n",
			(unsigned long) _count);
} // Iterator::run
