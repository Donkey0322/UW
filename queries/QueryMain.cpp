#include <dirent.h>
#include <new>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "Iterator.h"
#include "QueryPlans.h"
#include "Record.h"

// Apple clang exposes AddressSanitizer with __has_feature, not only the
// __SANITIZE_ADDRESS__ macro. Either one means this binary must not replace
// operator new, or the injection would bypass the sanitizer.
#if defined(__has_feature)
# if __has_feature(address_sanitizer)
#  define CS764_QUERY_NO_ALLOC_TRACK 1
# endif
#endif
#if defined(__SANITIZE_ADDRESS__)
# define CS764_QUERY_NO_ALLOC_TRACK 1
#endif

#ifndef CS764_QUERY_NO_ALLOC_TRACK
static int g_failAt = 0;
static int g_serial = 0;
static int g_outstanding = 0;

int queryAllocTracked ()
{
	return 1;
} // queryAllocTracked

void queryArmAllocFail (int const at)
{
	g_serial = 0;
	g_failAt = at;
} // queryArmAllocFail

int queryOutstanding ()
{
	return g_outstanding;
} // queryOutstanding

void * operator new (std::size_t bytes)
{
	if (bytes == 0)
		bytes = 1;
	if (g_failAt != 0)
	{
		++ g_serial;
		if (g_serial == g_failAt)
		{
			g_failAt = 0;
			throw std::bad_alloc ();
		}
	}
	void * const pointer = malloc (bytes);
	if (pointer == NULL)
		throw std::bad_alloc ();
	++ g_outstanding;
	return pointer;
} // operator new

void * operator new [] (std::size_t bytes)
{
	return operator new (bytes);
} // operator new[]

void operator delete (void * const pointer) noexcept
{
	if (pointer != NULL)
		-- g_outstanding;
	free (pointer);
} // operator delete

void operator delete [] (void * const pointer) noexcept
{
	operator delete (pointer);
} // operator delete[]

void operator delete (void * const pointer, std::size_t) noexcept
{
	operator delete (pointer);
} // operator delete

void operator delete [] (void * const pointer, std::size_t) noexcept
{
	operator delete (pointer);
} // operator delete[]
#else
int queryAllocTracked ()
{
	return 0;
} // queryAllocTracked

void queryArmAllocFail (int const)
{
} // queryArmAllocFail

int queryOutstanding ()
{
	return -1;
} // queryOutstanding
#endif

extern "C" int cs764_witness_key_fail;
extern "C" int cs764_join_grow_fail;
extern "C" int cs764_join_handoff_fail;

namespace
{

class IteratorHold
{
public:
	explicit IteratorHold (Iterator * iterator) : _iterator (iterator) {}
	~IteratorHold () { delete _iterator; }
	Iterator * get () const { return _iterator; }
private:
	Iterator * _iterator;
	IteratorHold (IteratorHold const &);
	IteratorHold & operator = (IteratorHold const &);
};

class RecordHold
{
public:
	explicit RecordHold (Record * row) : _row (row) {}
	~RecordHold () { delete _row; }
private:
	Record * _row;
	RecordHold (RecordHold const &);
	RecordHold & operator = (RecordHold const &);
};

struct Options
{
	int query;
	int limit;
	bool help;
	bool selfCheck;
	bool allocScan;
	bool execScan;
	char const * failPoint;
	QueryRequest request;

	Options ()
		: query (0), limit (-1), help (false), selfCheck (false), allocScan (false),
		  execScan (false), failPoint (NULL)
	{
		request.students = NULL;
		request.enrollment = NULL;
		request.courses = NULL;
		request.values = NULL;
		request.output = NULL;
	}
};

void usage ()
{
	fprintf (stderr,
			"usage: Query.exe --query N --output PATH [inputs] [--limit N]\n"
			"  --query 1|2|3 --students PATH --enrollment PATH --output PATH\n"
			"  --query 4 --students PATH --enrollment PATH --courses PATH --output PATH\n"
			"  --query 5|6 --values PATH --output PATH\n"
			"  --limit N   stop after N rows and do not report verification\n"
			"  --self-check --students PATH --enrollment PATH\n"
			"  --alloc-scan  fail each plan-build allocation in turn\n"
			"  --exec-scan   fail each allocation through build, init, and consume\n"
			"  --fail witness-keys|join-grow-first|join-grow-next|join-group-switch|join-spill-handoff\n");
} // usage

bool parseInt (char const * const text, int & value)
{
	if (text == NULL  ||  text [0] == '\0')
		return false;
	char * end = NULL;
	long parsed = strtol (text, & end, 10);
	if (end == text  ||  * end != '\0')
		return false;
	if (parsed > 2147483647L  ||  parsed < -2147483647L)
		return false;
	value = (int) parsed;
	return true;
} // parseInt

bool takeOption (char const * const arg, char const * const name, char const * & inlineValue)
{
	size_t const length = strlen (name);
	if (strncmp (arg, name, length) != 0)
		return false;
	if (arg [length] == '\0')
	{
		inlineValue = NULL;
		return true;
	}
	if (arg [length] == '=')
	{
		inlineValue = arg + length + 1;
		return true;
	}
	return false;
} // takeOption

bool nextValue (int argc, char * argv [], int & index, char const * const inlineValue,
		char const * & value)
{
	if (inlineValue != NULL)
	{
		value = inlineValue;
		return value [0] != '\0';
	}
	if (index + 1 >= argc)
		return false;
	++ index;
	value = argv [index];
	return value != NULL  &&  value [0] != '\0';
} // nextValue

bool knownFail (char const * const text)
{
	return strcmp (text, "witness-keys") == 0
			||  strcmp (text, "join-grow-first") == 0
			||  strcmp (text, "join-grow-next") == 0
			||  strcmp (text, "join-group-switch") == 0
			||  strcmp (text, "join-spill-handoff") == 0;
} // knownFail

bool parseOptions (int argc, char * argv [], Options & options)
{
	for (int index = 1;  index < argc;  ++ index)
	{
		char const * const arg = argv [index];
		char const * inlineValue = NULL;
		if (strcmp (arg, "--help") == 0)
		{
			options.help = true;
			return true;
		}
		if (strcmp (arg, "--self-check") == 0)
		{
			options.selfCheck = true;
			continue;
		}
		if (strcmp (arg, "--alloc-scan") == 0)
		{
			options.allocScan = true;
			continue;
		}
		if (strcmp (arg, "--exec-scan") == 0)
		{
			options.execScan = true;
			continue;
		}
		if (takeOption (arg, "--fail", inlineValue))
		{
			char const * text = NULL;
			if ( ! nextValue (argc, argv, index, inlineValue, text)  ||  ! knownFail (text))
			{
				fprintf (stderr, "error: invalid fail point\n");
				return false;
			}
			options.failPoint = text;
			continue;
		}
		if (takeOption (arg, "--query", inlineValue))
		{
			char const * text = NULL;
			if ( ! nextValue (argc, argv, index, inlineValue, text)
					||  ! parseInt (text, options.query))
			{
				fprintf (stderr, "error: invalid query\n");
				return false;
			}
			continue;
		}
		if (takeOption (arg, "--limit", inlineValue))
		{
			char const * text = NULL;
			if ( ! nextValue (argc, argv, index, inlineValue, text)
					||  ! parseInt (text, options.limit)  ||  options.limit < 0)
			{
				fprintf (stderr, "error: invalid limit\n");
				return false;
			}
			continue;
		}
		if (takeOption (arg, "--students", inlineValue))
		{
			if ( ! nextValue (argc, argv, index, inlineValue, options.request.students))
			{
				fprintf (stderr, "error: missing students path\n");
				return false;
			}
			continue;
		}
		if (takeOption (arg, "--enrollment", inlineValue))
		{
			if ( ! nextValue (argc, argv, index, inlineValue, options.request.enrollment))
			{
				fprintf (stderr, "error: missing enrollment path\n");
				return false;
			}
			continue;
		}
		if (takeOption (arg, "--courses", inlineValue))
		{
			if ( ! nextValue (argc, argv, index, inlineValue, options.request.courses))
			{
				fprintf (stderr, "error: missing courses path\n");
				return false;
			}
			continue;
		}
		if (takeOption (arg, "--values", inlineValue))
		{
			if ( ! nextValue (argc, argv, index, inlineValue, options.request.values))
			{
				fprintf (stderr, "error: missing values path\n");
				return false;
			}
			continue;
		}
		if (takeOption (arg, "--output", inlineValue))
		{
			if ( ! nextValue (argc, argv, index, inlineValue, options.request.output))
			{
				fprintf (stderr, "error: missing output path\n");
				return false;
			}
			continue;
		}
		fprintf (stderr, "error: unknown argument %s\n", arg);
		return false;
	}
	return true;
} // parseOptions

bool inputsPresent (Options const & options)
{
	if (options.selfCheck)
	{
		if (options.request.students != NULL  &&  options.request.enrollment != NULL)
			return true;
		fprintf (stderr, "error: missing students or enrollment path\n");
		return false;
	}
	if (options.execScan)
	{
		if (options.request.students != NULL  &&  options.request.enrollment != NULL
				&&  options.request.courses != NULL  &&  options.request.values != NULL
				&&  options.request.output != NULL)
			return true;
		fprintf (stderr, "error: exec-scan needs students, enrollment, courses, values, and output\n");
		return false;
	}
	if (options.query < 1  ||  options.query > 6)
	{
		fprintf (stderr, "error: invalid query\n");
		return false;
	}
	if (options.request.output == NULL)
	{
		fprintf (stderr, "error: missing output path\n");
		return false;
	}
	if (options.query >= 1  &&  options.query <= 4)
	{
		if (options.request.students == NULL  ||  options.request.enrollment == NULL)
		{
			fprintf (stderr, "error: missing students or enrollment path\n");
			return false;
		}
	}
	if (options.query == 4  &&  options.request.courses == NULL)
	{
		fprintf (stderr, "error: missing courses path\n");
		return false;
	}
	if ((options.query == 5  ||  options.query == 6)  &&  options.request.values == NULL)
	{
		fprintf (stderr, "error: missing values path\n");
		return false;
	}
	return true;
} // inputsPresent

void buildSelected (Options const & options, QueryPlan & plan)
{
	if (options.query == 1)
		buildQuery1 (options.request, plan);
	else if (options.query == 2)
		buildQuery2 (options.request, plan);
	else if (options.query == 3)
		buildQuery3 (options.request, plan);
	else if (options.query == 4)
		buildQuery4 (options.request, plan);
	else if (options.query == 5)
		buildQuery5 (options.request, plan);
	else if (options.query == 6)
		buildQuery6 (options.request, plan);
	else
		throw PlanError ("invalid query");
} // buildSelected

int runAllocScan (Options const & options)
{
	if ( ! queryAllocTracked ())
	{
		fprintf (stderr, "NOTE operator-new failure injection was not run\n");
		return 0;
	}
	int const before = queryOutstanding ();
	int failures = 0;
	for (int at = 1;  at < 5000;  ++ at)
	{
		int const now = queryOutstanding ();
		bool built = false;
		queryArmAllocFail (at);
		{
			QueryPlan plan;
			try
			{
				buildSelected (options, plan);
				built = true;
			}
			catch (std::bad_alloc const &)
			{
				queryArmAllocFail (0);
			}
			queryArmAllocFail (0);
		}
		if (queryOutstanding () != now)
		{
			fprintf (stderr, "ALLOCSCAN tracked=1 failures=%d cleaned=0 at=%d\n",
					failures, at);
			fprintf (stderr, "ALLOCS before=%d after=%d\n", now, queryOutstanding ());
			return 1;
		}
		if (built)
		{
			if (queryOutstanding () != before)
			{
				fprintf (stderr, "ALLOCSCAN tracked=1 failures=%d cleaned=0 at=%d\n",
						failures, at);
				fprintf (stderr, "ALLOCS before=%d after=%d\n", before, queryOutstanding ());
				return 1;
			}
			fprintf (stderr, "ALLOCSCAN tracked=1 failures=%d cleaned=1\n", failures);
			fprintf (stderr, "ALLOCS before=%d after=%d\n", before, queryOutstanding ());
			return 0;
		}
		++ failures;
	}
	fprintf (stderr, "error: allocation scan did not finish\n");
	return 1;
} // runAllocScan

struct Balance
{
	int live;
	int allocs;
	int temps;
};

int countTemps ()
{
	DIR * const dir = opendir ("/tmp");
	if (dir == NULL)
		return -1;
	int count = 0;
	while (dirent * ent = readdir (dir))
	{
		if (strncmp (ent->d_name, "cs764-exsort-", 13) == 0
				||  strncmp (ent->d_name, "cs764-join-", 11) == 0)
			++ count;
	}
	closedir (dir);
	return count;
} // countTemps

Balance takeBalance ()
{
	Balance balance;
	balance.live = Record::liveCount ();
	balance.allocs = queryOutstanding ();
	balance.temps = countTemps ();
	return balance;
} // takeBalance

bool balanced (Balance const & before, Balance const & after)
{
	return before.live == after.live
			&&  before.allocs == after.allocs
			&&  before.temps == after.temps;
} // balanced

void printBalance (Balance const & before, Balance const & after)
{
	fprintf (stderr, "LIVE before=%d after=%d\n", before.live, after.live);
	fprintf (stderr, "ALLOCS before=%d after=%d\n", before.allocs, after.allocs);
	fprintf (stderr, "TEMPS before=%d after=%d\n", before.temps, after.temps);
} // printBalance

void clearFailHooks ()
{
	cs764_witness_key_fail = 0;
	cs764_join_grow_fail = 0;
	cs764_join_handoff_fail = 0;
} // clearFailHooks

struct Disarm
{
	~Disarm ()
	{
		queryArmAllocFail (0);
		clearFailHooks ();
	}
};

void consumeAll (QueryPlan & plan)
{
	IteratorHold iterator (plan.root->init ());
	for (;;)
	{
		Record * const row = iterator.get ()->next ();
		if (row == NULL)
			return;
		RecordHold owned (row);
	}
} // consumeAll

void armFailPoint (char const * const point)
{
	clearFailHooks ();
	if (strcmp (point, "witness-keys") == 0)
		cs764_witness_key_fail = 1;
	else if (strcmp (point, "join-grow-first") == 0)
		cs764_join_grow_fail = 1;
	else if (strcmp (point, "join-grow-next") == 0)
		cs764_join_grow_fail = 2;
	else if (strcmp (point, "join-group-switch") == 0)
		cs764_join_handoff_fail = 2;
	else if (strcmp (point, "join-spill-handoff") == 0)
		cs764_join_handoff_fail = 1;
} // armFailPoint

int runFailPoint (Options const & options)
{
	Balance const before = takeBalance ();
	if (before.temps < 0)
	{
		fprintf (stderr, "error: cannot read temporary directory\n");
		return 1;
	}
	bool threw = false;
	{
		QueryPlan plan;
		Disarm disarm;
		armFailPoint (options.failPoint);
		try
		{
			buildSelected (options, plan);
			consumeAll (plan);
		}
		catch (std::bad_alloc const &)
		{
			threw = true;
		}
	}
	Balance const after = takeBalance ();
	fprintf (stderr, "POINT %s\n", options.failPoint);
	printBalance (before, after);
	if ( ! threw  ||  ! balanced (before, after))
		return 1;
	return 0;
} // runFailPoint

int runExecScan (Options const & options)
{
	if ( ! queryAllocTracked ())
	{
		fprintf (stderr, "NOTE operator-new failure injection was not run\n");
		return 0;
	}
	Balance const origin = takeBalance ();
	if (origin.temps < 0)
	{
		fprintf (stderr, "error: cannot read temporary directory\n");
		return 1;
	}
	int total = 0;
	for (int query = 1;  query <= 6;  ++ query)
	{
		Options current = options;
		current.query = query;
		int failures = 0;
		bool finished = false;
		for (int at = 1;  at < 20000;  ++ at)
		{
			Balance const before = takeBalance ();
			if (before.temps < 0)
			{
				fprintf (stderr, "error: cannot read temporary directory\n");
				return 1;
			}
			finished = false;
			{
				QueryPlan plan;
				Disarm disarm;
				queryArmAllocFail (at);
				try
				{
					buildSelected (current, plan);
					consumeAll (plan);
					finished = true;
				}
				catch (std::bad_alloc const &)
				{
				}
			}
			Balance const after = takeBalance ();
			if ( ! balanced (before, after))
			{
				fprintf (stderr, "EXECSCAN query=%d tracked=1 failures=%d cleaned=0 at=%d\n",
						query, failures, at);
				printBalance (before, after);
				return 1;
			}
			if (finished)
				break;
			++ failures;
		}
		if ( ! finished)
		{
			fprintf (stderr, "error: execution scan did not finish\n");
			return 1;
		}
		fprintf (stderr, "EXECSCAN query=%d tracked=1 failures=%d cleaned=1\n",
				query, failures);
		total += failures;
	}
	Balance const end = takeBalance ();
	if ( ! balanced (origin, end))
	{
		fprintf (stderr, "EXECSCAN tracked=1 queries=6 cleaned=0\n");
		printBalance (origin, end);
		return 1;
	}
	fprintf (stderr, "EXECSCAN tracked=1 queries=6 failures=%d cleaned=1\n", total);
	printBalance (origin, end);
	return 0;
} // runExecScan

int execute (Options const & options)
{
	QueryPlan plan;
	buildSelected (options, plan);
	int rows = 0;
	bool limited = false;
	{
		IteratorHold iterator (plan.root->init ());
		if (options.limit == 0)
			limited = true;
		else
		{
			for (;;)
			{
				Record * const row = iterator.get ()->next ();
				if (row == NULL)
					break;
				RecordHold owned (row);
				++ rows;
				if (options.limit > 0  &&  rows >= options.limit)
				{
					limited = true;
					break;
				}
			}
		}
	}
	fprintf (stderr, "query %d\nplan %s\n", options.query, plan.description);
	fprintf (stderr, "rows %d\n", rows);
	if (limited)
	{
		fprintf (stderr, "stopped early\n");
		return 0;
	}
	for (size_t i = 0;  i < plan.checked.size ();  ++ i)
	{
		if ( ! plan.checked [i]->sortVerified ())
			throw PlanError ("witness did not verify");
	}
	int inputVerified = 0;
	for (size_t i = 0;  i < plan.inputs.size ();  ++ i)
	{
		if (plan.inputs [i]->sortVerified ())
			++ inputVerified;
	}
	fprintf (stderr, "checks %lu\n", (unsigned long) plan.checked.size ());
	fprintf (stderr, "input-verified %d\n", inputVerified);
	fprintf (stderr, "verified 1\n");
	return 0;
} // execute

} // namespace

int main (int argc, char * argv [])
{
	Options options;
	if ( ! parseOptions (argc, argv, options))
		return 1;
	if (options.help)
	{
		usage ();
		return 0;
	}
	int modes = 0;
	if (options.selfCheck)
		++ modes;
	if (options.allocScan)
		++ modes;
	if (options.execScan)
		++ modes;
	if (options.failPoint != NULL)
		++ modes;
	if (modes > 1)
	{
		fprintf (stderr, "error: self-check, alloc-scan, exec-scan, and fail are different runs\n");
		return 1;
	}
	if ( ! inputsPresent (options))
		return 1;
	try
	{
		if (options.selfCheck)
		{
			int const before = queryOutstanding ();
			querySelfCheck (options.request.students, options.request.enrollment);
			fprintf (stderr, "self-check ok\n");
			if (queryAllocTracked ())
				fprintf (stderr, "ALLOCS before=%d after=%d\n", before, queryOutstanding ());
			else
				fprintf (stderr, "NOTE allocation balance was not measured\n");
			return 0;
		}
		if (options.allocScan)
			return runAllocScan (options);
		if (options.execScan)
			return runExecScan (options);
		if (options.failPoint != NULL)
			return runFailPoint (options);
		return execute (options);
	}
	catch (PlanError const & error)
	{
		fprintf (stderr, "error: %s\n", error.message ());
		return 1;
	}
	catch (std::bad_alloc const &)
	{
		fprintf (stderr, "error: bad_alloc\n");
		return 1;
	}
	catch (std::exception const & error)
	{
		fprintf (stderr, "error: %s\n", error.what ());
		return 1;
	}
} // main
