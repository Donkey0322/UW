#include "Sort.h"
#include "MemHierarchy.h"

SortPlan::SortPlan (Plan * const input) : _input (input)
{
	TRACE (false);
} // SortPlan::SortPlan

SortPlan::~SortPlan ()
{
	TRACE (false);
	delete _input;
} // SortPlan::~SortPlan

Iterator * SortPlan::init () const
{
	TRACE (false);
	return new SortIterator (this);
} // SortPlan::init

SortIterator::SortIterator (SortPlan const * const plan) :
	_plan (plan), _input (plan->_input->init ()),
	_consumed (0), _produced (0)
{
	TRACE (false);

	// consume everything into memory; the naive sort has no spill,
	// so the whole input must fit in the memory budget
	uint64_t bytes = 0;
	for (Record * row;  (row = _input->next ()) != NULL;  ++ _consumed)
	{
		bytes += row->size ();
		if (bytes > MEMORY_SIZE)
		{
			traceprintf ("naive in-memory sort: consumed %lu rows, "
					"%lu bytes exceeds memory size %lu\n",
					(unsigned long) (_consumed + 1),
					(unsigned long) (bytes),
					(unsigned long) (MEMORY_SIZE));
			FinalAssert (false);
		}
		_rows.push_back (row);
	}
	delete _input;

	// bubble sort
	size_t const n = _rows.size ();
	for (size_t pass = 0;  pass + 1 < n;  ++ pass)
	{
		bool swapped = false;
		for (size_t j = 0;  j + 1 < n - pass;  ++ j)
		{
			if (_rows [j]->compare (* _rows [j + 1]) > 0)
			{
				exchange (_rows [j], _rows [j + 1]);
				swapped = true;
			}
		}
		if ( ! swapped)  break;
	}

	traceprintf ("consumed %lu rows, %lu of %lu bytes of memory\n",
			(unsigned long) (_consumed),
			(unsigned long) (bytes),
			(unsigned long) (MEMORY_SIZE));
} // SortIterator::SortIterator

SortIterator::~SortIterator ()
{
	TRACE (false);

	// release rows the consumer never asked for
	for (size_t i = _produced;  i < _rows.size ();  ++ i)
		delete _rows [i];

	traceprintf ("produced %lu of %lu rows\n",
			(unsigned long) (_produced),
			(unsigned long) (_consumed));
} // SortIterator::~SortIterator

Record * SortIterator::next ()
{
	TRACE (false);

	if (_produced >= _rows.size ())  return NULL;

	return _rows [_produced ++];
} // SortIterator::next
