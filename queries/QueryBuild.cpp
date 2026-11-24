#include <new>
#include <vector>

#include "Filter.h"
#include "InStream.h"
#include "MergeJoin.h"
#include "Scan.h"
#include "Sort.h"
#include "Witness.h"
#include "Write.h"

#include "QueryPlans.h"

namespace
{

class PlanPtr
{
public:
	explicit PlanPtr (Plan * plan = NULL) : _plan (plan) {}
	~PlanPtr () { delete _plan; }
	Plan * get () const { return _plan; }
	Plan * release ()
	{
		Plan * plan = _plan;
		_plan = NULL;
		return plan;
	}
	void reset (Plan * plan)
	{
		delete _plan;
		_plan = plan;
	}
private:
	Plan * _plan;
	PlanPtr (PlanPtr const &);
	PlanPtr & operator = (PlanPtr const &);
};

void * allocateRaw (size_t bytes)
{
	return ::operator new (bytes);
} // allocateRaw

} // namespace

QueryHold::QueryHold (Plan * const plan) : _plan (plan) {}

QueryHold::~QueryHold ()
{
	delete _plan;
} // QueryHold::~QueryHold

Plan * QueryHold::release ()
{
	Plan * const plan = _plan;
	_plan = NULL;
	return plan;
} // QueryHold::release

QueryPlan::QueryPlan ()
	: root (NULL), description (NULL)
{
} // QueryPlan::QueryPlan

QueryPlan::~QueryPlan ()
{
	delete root;
	root = NULL;
} // QueryPlan::~QueryPlan

void QueryPlan::reset (Plan * plan)
{
	delete root;
	root = plan;
} // QueryPlan::reset

std::vector <int> queryKey (int const column)
{
	std::vector <int> keys;
	keys.push_back (column);
	return keys;
} // queryKey

std::vector <int> queryKey (int const first, int const second)
{
	std::vector <int> keys;
	keys.push_back (first);
	keys.push_back (second);
	return keys;
} // queryKey

Plan * queryScan (char const * const path)
{
	void * const memory = allocateRaw (sizeof (ScanPlan));
	try
	{
		new (memory) ScanPlan (path);
	}
	catch (...)
	{
		::operator delete (memory);
		throw;
	}
	return static_cast <ScanPlan *> (memory);
} // queryScan

Plan * queryWitness (Plan * const input)
{
	// WitnessPlan does not delete input when its constructor throws.
	void * memory = NULL;
	try
	{
		memory = allocateRaw (sizeof (WitnessPlan));
	}
	catch (...)
	{
		delete input;
		throw;
	}
	try
	{
		new (memory) WitnessPlan (input);
	}
	catch (...)
	{
		delete input;
		::operator delete (memory);
		throw;
	}
	return static_cast <WitnessPlan *> (memory);
} // queryWitness

Plan * queryInput (Plan * const input, std::vector <WitnessPlan *> & inputs)
{
	PlanPtr held (input);
	PlanPtr wrapped (queryWitness (held.release ()));
	inputs.push_back (static_cast <WitnessPlan *> (wrapped.get ()));
	return wrapped.release ();
} // queryInput

WitnessPlan * queryChecked (Plan * const input, std::vector <WitnessPlan *> & checked)
{
	PlanPtr held (input);
	PlanPtr wrapped (queryWitness (held.release ()));
	checked.push_back (static_cast <WitnessPlan *> (wrapped.get ()));
	return static_cast <WitnessPlan *> (wrapped.release ());
} // queryChecked

Plan * querySort (Plan * const input, std::vector <int> const & keys,
		SortMode const mode, int const counted)
{
	// SortPlan's function-try deletes input if the constructor throws.
	void * memory = NULL;
	try
	{
		memory = allocateRaw (sizeof (SortPlan));
	}
	catch (...)
	{
		delete input;
		throw;
	}
	try
	{
		new (memory) SortPlan (input, keys, mode, counted);
	}
	catch (...)
	{
		::operator delete (memory);
		throw;
	}
	return static_cast <SortPlan *> (memory);
} // querySort

Plan * queryFilter (Plan * const input, int const column, Op const op,
		char const * const value)
{
	// FilterPlan's function-try deletes input if the constructor throws.
	void * memory = NULL;
	try
	{
		memory = allocateRaw (sizeof (FilterPlan));
	}
	catch (...)
	{
		delete input;
		throw;
	}
	try
	{
		new (memory) FilterPlan (input, column, op, value);
	}
	catch (...)
	{
		::operator delete (memory);
		throw;
	}
	return static_cast <FilterPlan *> (memory);
} // queryFilter

Plan * queryJoin (Plan * const left, Plan * const right,
		std::vector <int> const & leftKeys, std::vector <int> const & rightKeys,
		JoinType const type)
{
	// The join constructor does not delete its children when it throws.
	void * memory = NULL;
	try
	{
		memory = allocateRaw (sizeof (MergeJoinPlan));
	}
	catch (...)
	{
		delete left;
		delete right;
		throw;
	}
	try
	{
		new (memory) MergeJoinPlan (left, right, leftKeys, rightKeys, type);
	}
	catch (...)
	{
		delete left;
		delete right;
		::operator delete (memory);
		throw;
	}
	return static_cast <MergeJoinPlan *> (memory);
} // queryJoin

Plan * queryInStream (Plan * const input, std::vector <int> const & keys,
		SortMode const mode, int const counted)
{
	// InStreamPlan's function-try deletes input if the constructor throws.
	void * memory = NULL;
	try
	{
		memory = allocateRaw (sizeof (InStreamPlan));
	}
	catch (...)
	{
		delete input;
		throw;
	}
	try
	{
		new (memory) InStreamPlan (input, keys, mode, counted);
	}
	catch (...)
	{
		::operator delete (memory);
		throw;
	}
	return static_cast <InStreamPlan *> (memory);
} // queryInStream

Plan * queryWrite (Plan * const input, char const * const path)
{
	// WritePlan does not delete input when its constructor throws.
	void * memory = NULL;
	try
	{
		memory = allocateRaw (sizeof (WritePlan));
	}
	catch (...)
	{
		delete input;
		throw;
	}
	try
	{
		new (memory) WritePlan (input, path);
	}
	catch (...)
	{
		delete input;
		::operator delete (memory);
		throw;
	}
	return static_cast <WritePlan *> (memory);
} // queryWrite

void querySelfCheck (char const * const students, char const * const enrollment)
{
	int const before = queryOutstanding ();

	Plan * scan = queryScan (students);
	bool threw = false;
	try
	{
		Plan * sorted = querySort (scan, queryKey (99), PLAIN, ALL_ROWS);
		delete sorted;
	}
	catch (PlanError const &)
	{
		threw = true;
	}
	if ( ! threw)
		throw PlanError ("self-check: invalid sort key was accepted");

	Plan * left = queryScan (students);
	Plan * right = queryScan (enrollment);
	threw = false;
	try
	{
		std::vector <int> empty;
		Plan * joined = queryJoin (left, right, empty, empty, INNER);
		delete joined;
	}
	catch (PlanError const &)
	{
		threw = true;
	}
	if ( ! threw)
		throw PlanError ("self-check: empty join key was accepted");

	Plan * filtered = queryScan (students);
	threw = false;
	try
	{
		Plan * bad = queryFilter (filtered, -1, EQ, "x");
		delete bad;
	}
	catch (PlanError const &)
	{
		threw = true;
	}
	if ( ! threw)
		throw PlanError ("self-check: invalid filter was accepted");

	Plan * grouped = queryScan (students);
	threw = false;
	try
	{
		Plan * bad = queryInStream (grouped, queryKey (0), COUNT, 99);
		delete bad;
	}
	catch (PlanError const &)
	{
		threw = true;
	}
	if ( ! threw)
		throw PlanError ("self-check: invalid count column was accepted");

	if (queryAllocTracked ()  &&  queryOutstanding () != before)
		throw PlanError ("self-check: allocation was not released");
} // querySelfCheck
