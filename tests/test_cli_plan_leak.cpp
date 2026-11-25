// Links against Test.cpp with CS764_CLI_MAIN renamed. Arms the Test.cpp
// adopt*() allocation hooks and checks that unpaired operator-new counts
// return to the starting value after each CLI construction failure.
#include <new>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(__has_feature)
#  if __has_feature(address_sanitizer)
#    define CS764_NO_ALLOC_TRACK 1
#  endif
#endif
#ifdef __SANITIZE_ADDRESS__
#  define CS764_NO_ALLOC_TRACK 1
#endif

int cs764_cli_main (int argc, char * argv []);
extern "C" int cs764_cli_fail_write_new;
extern "C" int cs764_cli_fail_witness_new;

#ifndef CS764_NO_ALLOC_TRACK

struct Slot
{
	void * pointer;
};

static Slot * g_slots = NULL;
static size_t g_slotCount = 0;
static size_t g_slotCap = 0;
static int g_outstanding = 0;

static void remember (void * const pointer)
{
	if (g_slotCount == g_slotCap)
	{
		size_t const next = g_slotCap == 0 ? 64 : g_slotCap * 2;
		Slot * const grown = (Slot *) realloc (g_slots, next * sizeof (Slot));
		if (grown == NULL)
			throw std::bad_alloc ();
		g_slots = grown;
		g_slotCap = next;
	}
	g_slots [g_slotCount].pointer = pointer;
	++ g_slotCount;
	++ g_outstanding;
} // remember

static void forget (void * const pointer)
{
	if (pointer == NULL)
		return;
	for (size_t i = 0;  i < g_slotCount;  ++ i)
	{
		if (g_slots [i].pointer == pointer)
		{
			g_slots [i] = g_slots [g_slotCount - 1];
			-- g_slotCount;
			-- g_outstanding;
			return;
		}
	}
} // forget

void * operator new (std::size_t bytes)
{
	if (bytes == 0)
		bytes = 1;
	void * const pointer = malloc (bytes);
	if (pointer == NULL)
		throw std::bad_alloc ();
	remember (pointer);
	return pointer;
} // operator new

void * operator new [] (std::size_t bytes)
{
	return operator new (bytes);
} // operator new[]

void operator delete (void * const pointer) noexcept
{
	forget (pointer);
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

static int outstanding ()
{
	return g_outstanding;
} // outstanding

#else

static int outstanding () { return 0; }

#endif

enum FailKind { FailWrite, FailOuterWitness };

static int runCase (char const * const name, FailKind const kind,
		int argc, char * argv [])
{
#ifndef CS764_NO_ALLOC_TRACK
	cs764_cli_fail_write_new = 0;
	cs764_cli_fail_witness_new = 0;
	if (kind == FailWrite)
		cs764_cli_fail_write_new = 1;
	else
		cs764_cli_fail_witness_new = 2;  // skip the inner witness; fail the outer

	int const before = outstanding ();
	int const status = cs764_cli_main (argc, argv);
	int const after = outstanding ();
	bool const hooksClear = cs764_cli_fail_write_new == 0
			&& cs764_cli_fail_witness_new == 0;
	bool const ok = status != 0  &&  after == before  &&  hooksClear;
	printf ("CASE %s status=%d allocs_before=%d allocs_after=%d cleaned=%d\n",
			name, status, before, after, ok ? 1 : 0);
	fflush (stdout);
	cs764_cli_fail_write_new = 0;
	cs764_cli_fail_witness_new = 0;
	return ok ? 0 : 1;
#else
	(void) kind;
	(void) argc;
	(void) argv;
	printf ("NOTE operator-new failure injection was not run; not counted as passed\n");
	printf ("CASE %s status=not-run allocs_before=0 allocs_after=0 cleaned=0\n", name);
	fflush (stdout);
	return 0;
#endif
} // runCase

int main ()
{
	char fixedIn [] = "build/cli-plan-leak/fixed.in";
	char fixedOut [] = "build/cli-plan-leak/fixed.out";
	char tsvIn [] = "build/cli-plan-leak/table.tsv";
	char tsvOut [] = "build/cli-plan-leak/table.out";

	char * fixedArgs [] = {
		(char *) "Test.exe",
		(char *) "--input", fixedIn,
		(char *) "--output", fixedOut,
		(char *) "--size", (char *) "1",
		(char *) "--count", (char *) "2",
		NULL
	};
	char * tsvArgs [] = {
		(char *) "Test.exe",
		(char *) "--tsv",
		(char *) "--input", tsvIn,
		(char *) "--output", tsvOut,
		(char *) "--keys", (char *) "0",
		NULL
	};

	int const fixedArgc = (int) (sizeof fixedArgs / sizeof fixedArgs [0]) - 1;
	int const tsvArgc = (int) (sizeof tsvArgs / sizeof tsvArgs [0]) - 1;

	int failed = 0;
	failed += runCase ("fixed_write_plan", FailWrite, fixedArgc, fixedArgs);
	failed += runCase ("tsv_write_plan", FailWrite, tsvArgc, tsvArgs);
	failed += runCase ("tsv_outer_witness_plan", FailOuterWitness, tsvArgc, tsvArgs);

#ifdef CS764_NO_ALLOC_TRACK
	printf ("SUMMARY not-run\n");
	return 0;
#else
	printf ("SUMMARY failed=%d\n", failed);
	fflush (stdout);
	return failed == 0 ? 0 : 1;
#endif
} // main
