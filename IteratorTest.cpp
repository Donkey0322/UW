#include <new>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/stat.h>

#include "InStream.h"
#include "Scan.h"
#include "Sort.h"
#include "Write.h"

// Direct SortIterator tests for ownership and per-iterator statistics.
// Records returned by next () are deleted by this test. Records never
// returned are deleted by SortIterator's destructor.

static int g_cases = 0;
static int g_failed = 0;

static void finish (char const * const name, bool const ok)
{
	++ g_cases;
	if (ok)
		printf ("PASS %s\n", name);
	else
	{
		++ g_failed;
		printf ("FAIL %s\n", name);
	}
	fflush (stdout);
} // finish

struct TempFile
{
	char const * path;
	TempFile (char const * const p) : path (p) {}
	~TempFile () { if (path != NULL) remove (path); }
}; // struct TempFile

struct SortRun
{
	Plan * scan;
	Plan * sort;
	SortIterator * it;

	SortRun (RowCount const count, RowSize const size, char const * const path)
		: scan (new ScanPlan (count, size, path)),
		  sort (new SortPlan (scan)),
		  it (NULL)
	{
		Iterator * const raw = sort->init ();
		it = dynamic_cast <SortIterator *> (raw);
		if (it == NULL)
			delete raw;
	}

	~SortRun ()
	{
		delete it;
		it = NULL;
		delete sort;  // also deletes scan
		sort = NULL;
		scan = NULL;
	}
}; // struct SortRun

static bool writeLines (char const * const path, char const * const * lines,
		size_t const count)
{
	FILE * const file = fopen (path, "w");
	if (file == NULL)
		return false;
	for (size_t i = 0;  i < count;  ++ i)
	{
		if (fputs (lines [i], file) < 0)
		{
			fclose (file);
			return false;
		}
		if (fputc ('\n', file) == EOF)
		{
			fclose (file);
			return false;
		}
	}
	fclose (file);
	return true;
} // writeLines

static int ceilLog2 (size_t const n)
{
	if (n <= 1)
		return 0;
	int bits = 0;
	size_t value = 1;
	while (value < n)
	{
		if (value > ((size_t) -1) / 2)
		{
			++ bits;
			break;
		}
		value *= 2;
		++ bits;
	}
	return bits;
} // ceilLog2

// Bound for this bottom-up merge sort: each of ceil(log2(N)) passes does
// at most N-1 comparisons. N < 2 does none.
static uint64_t comparisonUpperBound (size_t const n)
{
	if (n < 2)
		return 0;
	return (uint64_t) (n - 1) * (uint64_t) ceilLog2 (n);
} // comparisonUpperBound

static bool consumeAll (SortIterator * const it, RowCount const expected,
		bool const checkSorted)
{
	if (it == NULL)
		return false;

	uint64_t const comparisonsBefore = it->comparisonCount ();
	Record * previous = NULL;
	RowCount got = 0;
	bool sorted = true;

	for (;;)
	{
		Record * const row = it->next ();
		if (row == NULL)
			break;
		if (previous != NULL)
		{
			if (previous->compare (* row) > 0)
				sorted = false;
			delete previous;
		}
		previous = row;
		++ got;
	}
	delete previous;

	Record * const again = it->next ();
	bool const ok = again == NULL
			&& got == expected
			&& it->inputCount () == expected
			&& it->outputCount () == expected
			&& it->producedCount () == expected
			&& it->comparisonCount () == comparisonsBefore
			&& ( ! checkSorted  ||  sorted);
	return ok;
} // consumeAll

static void testEmpty ()
{
	SortRun run (0, 4, NULL);
	bool ok = run.it != NULL
			&& run.it->inputCount () == 0
			&& run.it->outputCount () == 0
			&& run.it->producedCount () == 0
			&& run.it->comparisonCount () == 0
			&& run.it->next () == NULL
			&& run.it->next () == NULL
			&& run.it->producedCount () == 0;
	finish ("empty_input", ok);
} // testEmpty

static void testSingle ()
{
	TempFile file ("/tmp/cs764-ims-single.txt");
	char const * lines [] = { "q" };
	bool ok = writeLines (file.path, lines, 1);
	if (ok)
	{
		SortRun run (1, 1, file.path);
		ok = run.it != NULL
				&& run.it->comparisonCount () == 0
				&& consumeAll (run.it, 1, true);
	}
	finish ("single_record_zero_comparisons", ok);
} // testSingle

// Hand trace, size-1 keys c a b, stable bottom-up merge sort:
//   width 1: merge(c, a) compares once and yields a c; b is left over.
//            sequence is a c b.
//   width 2: merge(a c, b) compares a?b (take a) and c?b (take b), then copies c.
//   total comparisons: 3. Sorted result: a b c.
static void testHandThree ()
{
	TempFile file ("/tmp/cs764-ims-hand3.txt");
	char const * lines [] = { "c", "a", "b" };
	bool ok = writeLines (file.path, lines, 3);
	if (ok)
	{
		SortRun run (3, 1, file.path);
		ok = run.it != NULL && run.it->comparisonCount () == 3
				&& run.it->fieldComparisonCount () == 3;
		if (run.it != NULL)
		{
			printf ("hand-case n=3 comparisons=%lu field_comparisons=%lu\n",
					(unsigned long) run.it->comparisonCount (),
					(unsigned long) run.it->fieldComparisonCount ());
			uint64_t const comparisons = run.it->comparisonCount ();
			uint64_t const fields = run.it->fieldComparisonCount ();
			Record outside (1);
			outside.compareKeys (outside, NULL, NULL);
			ok = ok && run.it->comparisonCount () == comparisons
					&& run.it->fieldComparisonCount () == fields
					&& comparisons <= comparisonUpperBound (3);
			ok = ok && consumeAll (run.it, 3, true);
		}
	}
	finish ("hand_case_three_comparisons", ok);
} // testHandThree

static void testFullConsume ()
{
	TempFile file ("/tmp/cs764-ims-full.txt");
	char const * lines [] = { "m", "a", "z", "a", "b", "q", "a" };
	bool ok = writeLines (file.path, lines, 7);
	if (ok)
	{
		SortRun run (7, 1, file.path);
		ok = run.it != NULL
				&& run.it->comparisonCount () >= 1
				&& run.it->comparisonCount () <= comparisonUpperBound (7);
		if (run.it != NULL)
			ok = ok && consumeAll (run.it, 7, true);
	}
	finish ("full_consume_seven", ok);
} // testFullConsume

static void testDestroyUntouched ()
{
	TempFile file ("/tmp/cs764-ims-untouched.txt");
	char const * lines [] = { "e", "d", "c", "b", "a" };
	bool ok = writeLines (file.path, lines, 5);
	if (ok)
	{
		SortRun run (5, 1, file.path);
		// Destructor drops every record. No next () call.
		ok = run.it != NULL
				&& run.it->inputCount () == 5
				&& run.it->outputCount () == 5
				&& run.it->producedCount () == 0
				&& run.it->comparisonCount () >= 1
				&& run.it->comparisonCount () <= comparisonUpperBound (5);
	}
	finish ("destroy_without_consuming", ok);
} // testDestroyUntouched

static void testPartial ()
{
	TempFile file ("/tmp/cs764-ims-partial.txt");
	char const * lines [] = { "f", "e", "d", "c", "b", "a" };
	bool ok = writeLines (file.path, lines, 6);
	if (ok)
	{
		SortRun run (6, 1, file.path);
		ok = run.it != NULL;
		if (ok)
		{
			uint64_t const comparisons = run.it->comparisonCount ();
			Record * const first = run.it->next ();
			Record * const second = run.it->next ();
			ok = first != NULL && second != NULL
					&& first->compare (* second) <= 0;
			delete first;
			delete second;
			// The other four are released by ~SortRun -> ~SortIterator.
			ok = ok
					&& run.it->producedCount () == 2
					&& run.it->inputCount () == 6
					&& run.it->outputCount () == 6
					&& run.it->comparisonCount () == comparisons
					&& comparisons <= comparisonUpperBound (6);
		}
	}
	finish ("destroy_after_partial_consume", ok);
} // testPartial

static void testNextAfterEnd ()
{
	TempFile file ("/tmp/cs764-ims-end.txt");
	char const * lines [] = { "d", "c", "b", "a" };
	bool ok = writeLines (file.path, lines, 4);
	if (ok)
	{
		SortRun run (4, 1, file.path);
		ok = run.it != NULL && consumeAll (run.it, 4, true);
		if (ok)
		{
			ok = run.it->next () == NULL
					&& run.it->next () == NULL
					&& run.it->producedCount () == 4
					&& run.it->inputCount () == 4;
		}
	}
	finish ("next_after_exhaustion", ok);
} // testNextAfterEnd

static void testTwoIterators ()
{
	TempFile firstFile ("/tmp/cs764-ims-iter-a.txt");
	TempFile secondFile ("/tmp/cs764-ims-iter-b.txt");
	char const * firstLines [] = { "b", "a" };       // exactly 1 comparison
	char const * secondLines [] = { "c", "a", "b" }; // exactly 3 comparisons
	bool ok = writeLines (firstFile.path, firstLines, 2)
			&& writeLines (secondFile.path, secondLines, 3);
	if (ok)
	{
		SortRun first (2, 1, firstFile.path);
		SortRun second (3, 1, secondFile.path);
		ok = first.it != NULL && second.it != NULL
				&& first.it->comparisonCount () == 1
				&& second.it->comparisonCount () == 3;

		if (ok)
		{
			Record * const taken = first.it->next ();
			ok = taken != NULL;
			delete taken;

			Record * const left = second.it->next ();
			Record * const right = second.it->next ();
			ok = ok && left != NULL && right != NULL;
			if (left != NULL && right != NULL)
			{
				// This compare is the test's, not the sort's.
				ok = ok && left->compare (* right) <= 0;
			}
			delete left;
			delete right;

			ok = ok
					&& first.it->comparisonCount () == 1
					&& second.it->comparisonCount () == 3
					&& first.it->producedCount () == 1
					&& second.it->producedCount () == 2
					&& first.it->inputCount () == 2
					&& second.it->inputCount () == 3;
		}
	}
	finish ("two_iterators_independent_stats", ok);
} // testTwoIterators

struct BoomSignal {};

class BoomIterator : public Iterator
{
public:
	static int live;
	explicit BoomIterator () : _produced (0) { ++ live; }
	~BoomIterator () { -- live; }
	Record * next ()
	{
		if (_produced >= 2)
			throw BoomSignal ();
		++ _produced;
		return new Record (1);
	}
private:
	int _produced;
}; // class BoomIterator

int BoomIterator::live = 0;

class BoomPlan : public Plan
{
public:
	Iterator * init () const { return new BoomIterator (); }
}; // class BoomPlan

class QuietIterator : public Iterator
{
public:
	static int live;
	QuietIterator () { ++ live; }
	~QuietIterator () { -- live; }
	Record * next () { return NULL; }
}; // class QuietIterator

int QuietIterator::live = 0;

class QuietPlan : public Plan
{
public:
	Iterator * init () const { return new QuietIterator (); }
}; // class QuietPlan

struct LimitGuard
{
	struct rlimit saved;
	void (* savedSignal) (int);
	LimitGuard (rlim_t const limit)
	{
		getrlimit (RLIMIT_FSIZE, & saved);
		struct rlimit next = saved;
		next.rlim_cur = limit;
		setrlimit (RLIMIT_FSIZE, & next);
		savedSignal = signal (SIGXFSZ, SIG_IGN);
	}
	~LimitGuard ()
	{
		setrlimit (RLIMIT_FSIZE, & saved);
		signal (SIGXFSZ, savedSignal);
	}
}; // struct LimitGuard

static void testBoomCleansUp ()
{
	int const recordsBefore = Record::liveCount ();
	int const iteratorsBefore = BoomIterator::live;
	int const sortsBefore = SortIterator::liveCount ();
	Plan * const sort = new SortPlan (new BoomPlan ());
	bool threw = false;
	try
	{
		Iterator * const it = sort->init ();
		delete it;
	}
	catch (BoomSignal const &)
	{
		threw = true;
	}
	int const recordsAfter = Record::liveCount ();
	int const iteratorsAfter = BoomIterator::live;
	int const sortsAfter = SortIterator::liveCount ();
	delete sort;
	printf ("cleanup-evidence boom records_before=%d records_after=%d iterators_before=%d iterators_after=%d sorts_before=%d sorts_after=%d\n",
			recordsBefore, recordsAfter, iteratorsBefore, iteratorsAfter,
			sortsBefore, sortsAfter);
	fflush (stdout);
	finish ("exception_after_two_records_cleans_up",
			threw
			&& recordsAfter == recordsBefore
			&& iteratorsAfter == iteratorsBefore
			&& sortsAfter == sortsBefore);
} // testBoomCleansUp

static void testWriteOpenCleansChild ()
{
	int const recordsBefore = Record::liveCount ();
	int const iteratorsBefore = QuietIterator::live;
	int const sortsBefore = SortIterator::liveCount ();
	Plan * const plan = new WritePlan (new SortPlan (new QuietPlan ()), "/tmp");
	bool threw = false;
	try
	{
		Iterator * const it = plan->init ();
		delete it;
	}
	catch (PlanError const &)
	{
		threw = true;
	}
	int const recordsAfter = Record::liveCount ();
	int const iteratorsAfter = QuietIterator::live;
	int const sortsAfter = SortIterator::liveCount ();
	delete plan;
	printf ("cleanup-evidence write-open records_before=%d records_after=%d iterators_before=%d iterators_after=%d sorts_before=%d sorts_after=%d\n",
			recordsBefore, recordsAfter, iteratorsBefore, iteratorsAfter,
			sortsBefore, sortsAfter);
	fflush (stdout);
	finish ("write_open_failure_releases_child",
			threw
			&& recordsAfter == recordsBefore
			&& iteratorsAfter == iteratorsBefore
			&& sortsAfter == sortsBefore);
} // testWriteOpenCleansChild

static void testWriteLimitReleasesRecords ()
{
	TempFile file ("/tmp/cs764-ims-wlimit.txt");
	int const recordsBefore = Record::liveCount ();
	int const sortsBefore = SortIterator::liveCount ();
	bool threw = false;
	{
		LimitGuard const limit (0);
		Plan * const plan = new WritePlan (
				new SortPlan (new ScanPlan (3, 1, NULL)), file.path);
		Iterator * it = NULL;
		try
		{
			it = plan->init ();
			it->run ();
		}
		catch (PlanError const &)
		{
			threw = true;
		}
		delete it;
		delete plan;
	}
	int const recordsAfter = Record::liveCount ();
	int const sortsAfter = SortIterator::liveCount ();
	printf ("cleanup-evidence write-flush records_before=%d records_after=%d sorts_before=%d sorts_after=%d threw=%d\n",
			recordsBefore, recordsAfter, sortsBefore, sortsAfter, threw ? 1 : 0);
	fflush (stdout);
	finish ("write_flush_failure_releases_records",
			threw && recordsAfter == recordsBefore && sortsAfter == sortsBefore);
} // testWriteLimitReleasesRecords

static void testDirectoryAndReadStatus ()
{
	int const recordsBefore = Record::liveCount ();
	Plan * const scan = new ScanPlan (4, 1, "/tmp");
	bool directoryThrew = false;
	try
	{
		Iterator * const it = scan->init ();
		delete it;
	}
	catch (PlanError const & error)
	{
		directoryThrew = error.message () != NULL
				&& strstr (error.message (), "cannot read input file") != NULL;
	}
	delete scan;

	TempFile emptyFile ("/tmp/cs764-ims-empty-read.txt");
	TempFile partialFile ("/tmp/cs764-ims-partial-read.txt");
	TempFile fullFile ("/tmp/cs764-ims-full-read.txt");
	bool statuses = false;
	FILE * empty = fopen (emptyFile.path, "w");
	if (empty != NULL)  fclose (empty);
	FILE * partial = fopen (partialFile.path, "w");
	if (partial != NULL)
	{
		fputs ("ab\n", partial);
		fclose (partial);
	}
	FILE * full = fopen (fullFile.path, "w");
	if (full != NULL)
	{
		fputs ("abcd\n", full);
		fclose (full);
	}

	Record probe (4);
	FILE * directory = fopen ("/tmp", "r");
	FILE * emptyIn = fopen (emptyFile.path, "r");
	FILE * partialIn = fopen (partialFile.path, "r");
	FILE * fullIn = fopen (fullFile.path, "r");
	if (directory != NULL && emptyIn != NULL && partialIn != NULL && fullIn != NULL)
	{
		ReadStatus const directoryStatus = probe.read (directory);
		ReadStatus const emptyStatus = probe.read (emptyIn);
		ReadStatus const partialStatus = probe.read (partialIn);
		ReadStatus const fullStatus = probe.read (fullIn);
		statuses = directoryStatus == ReadError
				&& emptyStatus == ReadEof
				&& partialStatus == ReadEof
				&& fullStatus == ReadOk;
	}
	if (directory != NULL)  fclose (directory);
	if (emptyIn != NULL)  fclose (emptyIn);
	if (partialIn != NULL)  fclose (partialIn);
	if (fullIn != NULL)  fclose (fullIn);

	int const recordsAfter = Record::liveCount ();
	finish ("directory_and_read_status",
			directoryThrew
			&& statuses
			&& recordsAfter == recordsBefore + 1);
	// probe is still alive until this function returns
} // testDirectoryAndReadStatus

static bool fileEquals (char const * const path, char const * const text)
{
	FILE * const file = fopen (path, "r");
	if (file == NULL)
		return false;
	char buffer [64];
	size_t const n = fread (buffer, 1, sizeof buffer - 1, file);
	int const bad = ferror (file);
	fclose (file);
	buffer [n] = '\0';
	return bad == 0 && strcmp (buffer, text) == 0;
} // fileEquals

// Load N records and count pointer-buffer growth separately from the
// payload allocation each Record performs itself.
static void testLoadReallocations ()
{
	RowCount const n = 1024;
	int const liveBefore = Record::liveCount ();
	size_t const payloadBefore = Record::payloadAllocationCount ();
	size_t const reallocBefore = SortIterator::loadPointerReallocations ();
	size_t payload = 0;
	size_t reallocs = 0;
	bool constructed = false;
	{
		SortRun run (n, 4, NULL);
		constructed = run.it != NULL && run.it->inputCount () == n;
		payload = Record::payloadAllocationCount () - payloadBefore;
		reallocs = SortIterator::loadPointerReallocations () - reallocBefore;
	}
	int const liveAfter = Record::liveCount ();
	// Geometric growth is O(log N). One reallocation per record is 1024.
	size_t const bound = (size_t) (2 * ceilLog2 ((size_t) n) + 4);
	printf ("alloc-stats n=%lu payload_allocations=%lu pointer_reallocs=%lu bound=%lu\n",
			(unsigned long) n,
			(unsigned long) payload,
			(unsigned long) reallocs,
			(unsigned long) bound);
	fflush (stdout);
	finish ("load_pointer_reallocs_are_logarithmic",
			constructed
			&& liveAfter == liveBefore
			&& payload == (size_t) n
			&& reallocs >= 1
			&& reallocs <= bound
			&& reallocs < payload);
} // testLoadReallocations

// Public tests loop on next () and delete the iterator. They do not call
// run () or commit (). These tests do the same.
static int consumeByNext (Iterator * const it, bool * const completed,
		bool * const writeError)
{
	int got = 0;
	* completed = false;
	* writeError = false;
	try
	{
		for (;;)
		{
			Record * const row = it->next ();
			if (row == NULL)
			{
				* completed = true;
				break;
			}
			delete row;
			++ got;
		}
	}
	catch (PlanError const & error)
	{
		* writeError = error.message () != NULL
				&& strstr (error.message (), "cannot write output file") != NULL;
	}
	return got;
} // consumeByNext

static void testWriteByNextOnly ()
{
	TempFile input ("/tmp/cs764-ims-next-in.txt");
	TempFile output ("/tmp/cs764-ims-next-out.txt");
	char const * lines [] = { "c", "a", "b" };
	bool ok = writeLines (input.path, lines, 3);
	int const liveBefore = Record::liveCount ();
	if (ok)
	{
		Plan * const plan = new WritePlan (
				new SortPlan (new ScanPlan (3, 1, input.path)), output.path);
		Iterator * it = NULL;
		bool completed = false;
		bool writeError = false;
		int got = 0;
		try
		{
			it = plan->init ();
			got = consumeByNext (it, & completed, & writeError);
			Record * const again = it->next ();
			ok = again == NULL;
			it->commit ();
			it->commit ();
			Record * const afterCommit = it->next ();
			ok = ok && afterCommit == NULL && ! writeError && completed && got == 3
					&& fileEquals (output.path, "a\nb\nc\n");
		}
		catch (PlanError const &)
		{
			ok = false;
		}
		delete it;
		delete plan;
		ok = ok && Record::liveCount () == liveBefore
				&& fileEquals (output.path, "a\nb\nc\n");
	}
	finish ("write_next_without_run_or_commit", ok);
} // testWriteByNextOnly

static void testWriteNextFlushFails ()
{
	TempFile output ("/tmp/cs764-ims-next-limit.txt");
	int const liveBefore = Record::liveCount ();
	int const sortsBefore = SortIterator::liveCount ();
	bool completed = true;
	bool writeError = false;
	int got = -1;
	{
		LimitGuard const limit (0);
		Plan * const plan = new WritePlan (
				new SortPlan (new ScanPlan (3, 1, NULL)), output.path);
		Iterator * it = NULL;
		try
		{
			it = plan->init ();
			got = consumeByNext (it, & completed, & writeError);
		}
		catch (PlanError const &)
		{
			writeError = false;
		}
		delete it;
		delete plan;
	}
	int const liveAfter = Record::liveCount ();
	int const sortsAfter = SortIterator::liveCount ();
	printf ("write-next-flush got=%d completed=%d write_error=%d live_before=%d live_after=%d\n",
			got, completed ? 1 : 0, writeError ? 1 : 0, liveBefore, liveAfter);
	fflush (stdout);
	finish ("write_next_flush_failure",
			got == 3
			&& ! completed
			&& writeError
			&& liveAfter == liveBefore
			&& sortsAfter == sortsBefore);
} // testWriteNextFlushFails

// Forwards only next (). It does not call commit () on the child.
class NextOnlyIterator : public Iterator
{
public:
	explicit NextOnlyIterator (Iterator * const input) : _input (input) {}
	~NextOnlyIterator () { delete _input; }
	Record * next () { return _input->next (); }
private:
	Iterator * const _input;
}; // class NextOnlyIterator

class NextOnlyPlan : public Plan
{
public:
	explicit NextOnlyPlan (Plan * const input) : _input (input) {}
	~NextOnlyPlan () { delete _input; }
	Iterator * init () const { return new NextOnlyIterator (_input->init ()); }
private:
	Plan * const _input;
}; // class NextOnlyPlan

static bool writeRaw (char const * const path, char const * const text)
{
	FILE * const file = fopen (path, "w");
	if (file == NULL)
		return false;
	size_t const n = strlen (text);
	bool const ok = fwrite (text, 1, n, file) == n;
	fclose (file);
	return ok;
} // writeRaw

static std::vector<int> keyList (int const a)
{
	std::vector<int> keys;
	keys.push_back (a);
	return keys;
} // keyList

static std::vector<int> keyList (int const a, int const b)
{
	std::vector<int> keys;
	keys.push_back (a);
	keys.push_back (b);
	return keys;
} // keyList

static int drain (Iterator * const it)
{
	int count = 0;
	for (;;)
	{
		Record * const row = it->next ();
		if (row == NULL)
			break;
		delete row;
		++ count;
	}
	return count;
} // drain

static void testTsvFieldComparisons ()
{
	TempFile file ("/tmp/cs764-ims-tsv-fields.txt");
	bool ok = writeRaw (file.path, "k\tv\nk\tb\nk\ta\n");
	int const liveBefore = Record::liveCount ();
	if (ok)
	{
		ScanPlan * const scan = new ScanPlan (file.path);
		SortPlan * const sort = new SortPlan (scan, keyList (0, 1));
		SortIterator * it = NULL;
		try
		{
			it = dynamic_cast <SortIterator *> (sort->init ());
			ok = it != NULL && it->inputCount () == 2
					&& it->comparisonCount () == 1
					&& it->fieldComparisonCount () == 2;
			printf ("tsv-fields comparisons=%lu field_comparisons=%lu\n",
					it == NULL ? 0ul : (unsigned long) it->comparisonCount (),
					it == NULL ? 0ul : (unsigned long) it->fieldComparisonCount ());
			if (it != NULL)
			{
				uint64_t const comparisons = it->comparisonCount ();
				drain (it);
				ok = ok && it->comparisonCount () == comparisons;
			}
		}
		catch (PlanError const &)
		{
			ok = false;
		}
		delete it;
		delete sort;
		ok = ok && Record::liveCount () == liveBefore;
	}
	fflush (stdout);
	finish ("tsv_tuple_and_field_comparisons", ok);
} // testTsvFieldComparisons

static void testTsvStableAndWitness ()
{
	TempFile input ("/tmp/cs764-ims-tsv-stable.txt");
	TempFile output ("/tmp/cs764-ims-tsv-stable-out.txt");
	bool ok = writeRaw (input.path,
			"k\tother\n"
			"k\ta\n"
			"m\tb\n"
			"k\tc\n");
	int const liveBefore = Record::liveCount ();
	WitnessPlan * witness = NULL;
	if (ok)
	{
		ScanPlan * const scan = new ScanPlan (input.path);
		WitnessPlan * const in = new WitnessPlan (scan);
		SortPlan * const sort = new SortPlan (in, keyList (0));
		witness = new WitnessPlan (sort);
		Plan * const plan = new WritePlan (witness, output.path);
		Iterator * it = NULL;
		try
		{
			it = plan->init ();
			int const got = drain (it);
			bool const verified = witness->sortVerified ();
			ok = got == 3 && verified
					&& fileEquals (output.path, "k\ta\nk\tc\nm\tb\n");
			printf ("tsv-stable verified=%d rows=%d\n", verified ? 1 : 0, got);
		}
		catch (PlanError const &)
		{
			ok = false;
		}
		delete it;
		delete plan;
	}
	fflush (stdout);
	finish ("tsv_stable_witness_by_next",
			ok && Record::liveCount () == liveBefore);
} // testTsvStableAndWitness

static bool witnessRejects (char const * const text, SortDefect const defect,
		char const * const needle)
{
	TempFile input ("/tmp/cs764-ims-tsv-bad.txt");
	if ( ! writeRaw (input.path, text))
		return false;
	int const liveBefore = Record::liveCount ();
	ScanPlan * const scan = new ScanPlan (input.path);
	WitnessPlan * const in = new WitnessPlan (scan);
	SortPlan * const sort = new SortPlan (in, keyList (0));
	sort->setDefect (defect);
	WitnessPlan * const out = new WitnessPlan (sort);
	Iterator * it = NULL;
	bool threw = false;
	try
	{
		it = out->init ();
		drain (it);
	}
	catch (PlanError const & error)
	{
		threw = error.message () != NULL
				&& strstr (error.message (), needle) != NULL;
	}
	delete it;
	bool const verified = out->sortVerified ();
	delete out;
	printf ("witness-negative defect=%d threw=%d verified=%d live=%d needle=%s\n",
			(int) defect, threw ? 1 : 0, verified ? 1 : 0,
			Record::liveCount (), needle);
	fflush (stdout);
	return threw && ! verified && Record::liveCount () == liveBefore;
} // witnessRejects

static void testWitnessNegatives ()
{
	char const * const text = "k\tother\na\tkeep\nb\tkeep\n";
	bool const disorder = witnessRejects (text, SortDisorder, "out of order");
	bool const dropped = witnessRejects (text, SortDropLast, "row count");
	bool const mutated = witnessRejects (text, SortMutateNonKey, "row contents");
	finish ("witness_rejects_disorder_drop_and_edit",
			disorder && dropped && mutated);
} // testWitnessNegatives

static void testWitnessEarlyStop ()
{
	TempFile input ("/tmp/cs764-ims-tsv-early.txt");
	bool ok = writeRaw (input.path, "k\tv\nb\t1\na\t2\n");
	int const liveBefore = Record::liveCount ();
	if (ok)
	{
		WitnessPlan * const out = new WitnessPlan (
				new SortPlan (new WitnessPlan (new ScanPlan (input.path)), keyList (0)));
		Iterator * it = NULL;
		try
		{
			it = out->init ();
			Record * const row = it->next ();
			ok = row != NULL;
			delete row;
			delete it;
			it = NULL;
			ok = ok && ! out->sortVerified ();
		}
		catch (PlanError const &)
		{
			ok = false;
		}
		delete it;
		delete out;
	}
	finish ("witness_early_stop_is_not_verified",
			ok && Record::liveCount () == liveBefore);
} // testWitnessEarlyStop

static void testTsvErrorsByNext ()
{
	TempFile bad ("/tmp/cs764-ims-tsv-badcols.txt");
	TempFile good ("/tmp/cs764-ims-tsv-good.txt");
	bool ok = writeRaw (bad.path, "a\tb\n1\t2\t3\n")
			&& writeRaw (good.path, "a\tb\n1\t2\n");
	int const liveBefore = Record::liveCount ();
	bool badColumns = false;
	bool badKey = false;
	if (ok)
	{
		Plan * const scan = new ScanPlan (bad.path);
		Plan * const sort = new SortPlan (scan, keyList (0));
		Iterator * it = NULL;
		try
		{
			it = sort->init ();
			drain (it);
		}
		catch (PlanError const & error)
		{
			badColumns = error.message () != NULL
					&& strstr (error.message (), "tsv format error") != NULL;
		}
		delete it;
		delete sort;

		try
		{
			Plan * const rejected = new SortPlan (new ScanPlan (good.path), keyList (4));
			delete rejected;
		}
		catch (PlanError const & error)
		{
			badKey = error.message () != NULL
					&& strstr (error.message (), "invalid sort key") != NULL;
		}
	}
	finish ("tsv_bad_columns_and_invalid_key_by_next",
			badColumns && badKey && Record::liveCount () == liveBefore);
} // testTsvErrorsByNext

static WitnessPlan * witnessedSort (Plan * const input, std::vector<int> const & keys)
{
	return new WitnessPlan (new SortPlan (new WitnessPlan (input), keys));
} // witnessedSort

static void testWitnessRunsStaySeparate ()
{
	TempFile input ("/tmp/cs764-ims-witness-rerun.txt");
	bool ok = writeRaw (input.path, "k\tv\nb\t1\na\t2\nc\t3\n");
	int const liveBefore = Record::liveCount ();
	if (ok)
	{
		WitnessPlan * const out = witnessedSort (new ScanPlan (input.path), keyList (0));
		Iterator * first = NULL;
		Iterator * second = NULL;
		try
		{
			first = out->init ();
			WitnessIterator * const firstWitness = dynamic_cast <WitnessIterator *> (first);
			int const rows = drain (first);
			ok = rows == 3 && firstWitness != NULL && firstWitness->sortVerified ()
					&& out->sortVerified ();

			second = out->init ();
			WitnessIterator * const secondWitness = dynamic_cast <WitnessIterator *> (second);
			ok = ok && secondWitness != NULL && ! secondWitness->sortVerified ()
					&& ! out->sortVerified ();
			Record * const partial = second->next ();
			ok = ok && partial != NULL && ! secondWitness->sortVerified ()
					&& ! out->sortVerified ();
			delete partial;
			delete second;
			second = NULL;
			ok = ok && firstWitness->sortVerified () && ! out->sortVerified ();

			second = out->init ();
			WitnessIterator * const again = dynamic_cast <WitnessIterator *> (second);
			ok = ok && again != NULL && drain (second) == 3 && again->sortVerified ()
					&& out->sortVerified ();
			printf ("witness-rerun rows=3 second_verified=%d plan_verified=%d\n",
					again != NULL && again->sortVerified () ? 1 : 0,
					out->sortVerified () ? 1 : 0);
		}
		catch (PlanError const &)
		{
			ok = false;
		}
		delete second;
		delete first;
		delete out;
	}
	fflush (stdout);
	finish ("witness_second_run_has_its_own_summary",
			ok && Record::liveCount () == liveBefore);
} // testWitnessRunsStaySeparate

static void testWitnessIteratorsInterleaved ()
{
	TempFile input ("/tmp/cs764-ims-witness-interleave.txt");
	bool ok = writeRaw (input.path, "k\tv\nb\t1\na\t2\nc\t3\n");
	int const liveBefore = Record::liveCount ();
	if (ok)
	{
		WitnessPlan * const out = witnessedSort (new ScanPlan (input.path), keyList (0));
		Iterator * first = NULL;
		Iterator * second = NULL;
		try
		{
			first = out->init ();
			second = out->init ();
			WitnessIterator * const older = dynamic_cast <WitnessIterator *> (first);
			WitnessIterator * const newer = dynamic_cast <WitnessIterator *> (second);
			ok = older != NULL && newer != NULL && ! out->sortVerified ();
			int olderRows = 0;
			int newerRows = 0;
			for (;;)
			{
				Record * const left = first->next ();
				Record * const right = second->next ();
				if (left == NULL && right == NULL)
					break;
				if (left != NULL)
				{
					delete left;
					++ olderRows;
				}
				if (right != NULL)
				{
					delete right;
					++ newerRows;
				}
			}
			ok = ok && olderRows == 3 && newerRows == 3
					&& older->sortVerified () && newer->sortVerified ()
					&& out->sortVerified ();
			printf ("witness-interleave older=%d newer=%d plan=%d\n",
					older->sortVerified () ? 1 : 0, newer->sortVerified () ? 1 : 0,
					out->sortVerified () ? 1 : 0);
		}
		catch (PlanError const &)
		{
			ok = false;
		}
		delete second;
		delete first;
		delete out;
	}
	fflush (stdout);
	finish ("witness_interleaved_iterators",
			ok && Record::liveCount () == liveBefore);
} // testWitnessIteratorsInterleaved

static void testOlderIteratorDoesNotVerifyNewer ()
{
	TempFile input ("/tmp/cs764-ims-witness-older.txt");
	bool ok = writeRaw (input.path, "k\tv\nb\t1\na\t2\nc\t3\n");
	int const liveBefore = Record::liveCount ();
	if (ok)
	{
		WitnessPlan * const out = witnessedSort (new ScanPlan (input.path), keyList (0));
		Iterator * older = NULL;
		Iterator * newer = NULL;
		try
		{
			older = out->init ();
			newer = out->init ();
			WitnessIterator * const olderWitness = dynamic_cast <WitnessIterator *> (older);
			WitnessIterator * const newerWitness = dynamic_cast <WitnessIterator *> (newer);
			ok = olderWitness != NULL && newerWitness != NULL && ! out->sortVerified ();
			ok = ok && drain (older) == 3 && olderWitness->sortVerified ()
					&& ! newerWitness->sortVerified () && ! out->sortVerified ();
			Record * const one = newer->next ();
			ok = ok && one != NULL && ! newerWitness->sortVerified ()
					&& ! out->sortVerified ();
			delete one;
			ok = ok && drain (newer) == 2 && newerWitness->sortVerified ()
					&& out->sortVerified () && olderWitness->sortVerified ();
			printf ("witness-older-finished newer_during=%d plan_after=%d\n",
					1, out->sortVerified () ? 1 : 0);
		}
		catch (PlanError const &)
		{
			ok = false;
		}
		delete newer;
		delete older;
		delete out;
	}
	fflush (stdout);
	finish ("witness_older_completion_does_not_verify_newer",
			ok && Record::liveCount () == liveBefore);
} // testOlderIteratorDoesNotVerifyNewer

static void testWitnessFailureDoesNotStick ()
{
	TempFile input ("/tmp/cs764-ims-witness-stick.txt");
	bool ok = writeRaw (input.path, "k\tv\na\t1\nb\t2\n");
	int const liveBefore = Record::liveCount ();
	if (ok)
	{
		WitnessPlan * const inputWitness = new WitnessPlan (new ScanPlan (input.path));
		SortPlan * const sort = new SortPlan (inputWitness, keyList (0));
		WitnessPlan * const out = new WitnessPlan (sort);
		Iterator * it = NULL;
		try
		{
			it = out->init ();
			ok = drain (it) == 2 && out->sortVerified ()
					&& dynamic_cast <WitnessIterator *> (it)->sortVerified ();
			delete it;
			it = NULL;
			sort->setDefect (SortDropLast);
			it = out->init ();
			WitnessIterator * const failed = dynamic_cast <WitnessIterator *> (it);
			ok = ok && failed != NULL && ! failed->sortVerified () && ! out->sortVerified ();
			bool threw = false;
			try
			{
				drain (it);
			}
			catch (PlanError const & error)
			{
				threw = error.message () != NULL
						&& strstr (error.message (), "row count") != NULL;
			}
			ok = ok && threw && ! failed->sortVerified () && ! out->sortVerified ();
			printf ("witness-defect-after-success threw=%d plan_verified=%d iterator_verified=%d\n",
					threw ? 1 : 0, out->sortVerified () ? 1 : 0,
					failed->sortVerified () ? 1 : 0);
		}
		catch (PlanError const &)
		{
			ok = false;
		}
		delete it;
		delete out;
	}
	fflush (stdout);
	finish ("witness_later_failure_clears_verified",
			ok && Record::liveCount () == liveBefore);
} // testWitnessFailureDoesNotStick

static bool nestedSortOk (char const * const text, int const rows,
		bool const comparePlans)
{
	TempFile input ("/tmp/cs764-ims-nested.txt");
	if ( ! writeRaw (input.path, text))
		return false;

	uint64_t plainInner = 0;
	uint64_t plainOuter = 0;
	if (comparePlans)
	{
		SortPlan * const inner = new SortPlan (new ScanPlan (input.path), keyList (0));
		SortPlan * const outer = new SortPlan (inner, keyList (1));
		Iterator * const plain = outer->init ();
		SortIterator * const plainOuterIt = dynamic_cast <SortIterator *> (plain);
		if (plainOuterIt == NULL)
		{
			delete plain;
			delete outer;
			return false;
		}
		// The last merge compares inside next (). Drain before sampling so
		// this count includes that pass, the same point as the witnessed sort.
		drain (plain);
		plainOuter = plainOuterIt->comparisonCount ();
		plainInner = inner->finishedComparisonCount ();
		delete plain;
		delete outer;
	}

	ScanPlan * const scan = new ScanPlan (input.path);
	WitnessPlan * const bottom = new WitnessPlan (scan);
	SortPlan * const inner = new SortPlan (bottom, keyList (0));
	WitnessPlan * const middle = new WitnessPlan (inner);
	SortPlan * const outer = new SortPlan (middle, keyList (1));
	WitnessPlan * const top = new WitnessPlan (outer);
	bool ok = scan->columnCount () == 2 && inner->columnCount () == 2
			&& middle->columnCount () == 2 && outer->columnCount () == 2
			&& top->columnCount () == 2;
	Iterator * it = NULL;
	try
	{
		it = top->init ();
		WitnessIterator * const topWitness = dynamic_cast <WitnessIterator *> (it);
		ok = ok && topWitness != NULL && ! top->sortVerified ()
				&& drain (it) == rows && topWitness->sortVerified ()
				&& top->sortVerified () && middle->sortVerified ();
		delete it;
		it = NULL;
		if (comparePlans)
		{
			ok = ok && inner->finishedComparisonCount () == plainInner
					&& outer->finishedComparisonCount () == plainOuter;
			printf ("witness-nested rows=%d inner_comparisons=%lu outer_comparisons=%lu\n",
					rows, (unsigned long) plainInner, (unsigned long) plainOuter);
		}
	}
	catch (PlanError const &)
	{
		ok = false;
	}
	delete it;
	delete top;
	return ok;
} // nestedSortOk

static void testNestedWitness ()
{
	int const liveBefore = Record::liveCount ();
	bool const several = nestedSortOk ("k\tv\nb\t1\na\t3\nc\t2\na\t0\n", 4, true);
	bool const empty = nestedSortOk ("k\tv\n", 0, true);
	bool const single = nestedSortOk ("k\tv\nq\t1\n", 1, true);
	finish ("nested_witness_verifies_and_feeds_outer_sort",
			several && empty && single && Record::liveCount () == liveBefore);
} // testNestedWitness

static void testNestedInnerFailure ()
{
	TempFile input ("/tmp/cs764-ims-nested-fail.txt");
	bool ok = writeRaw (input.path, "k\tv\nb\t1\na\t2\nc\t3\n");
	int const liveBefore = Record::liveCount ();
	if (ok)
	{
		SortPlan * const inner = new SortPlan (
				new WitnessPlan (new ScanPlan (input.path)), keyList (0));
		inner->setDefect (SortDropLast);
		WitnessPlan * const middle = new WitnessPlan (inner);
		SortPlan * const outer = new SortPlan (middle, keyList (1));
		WitnessPlan * const top = new WitnessPlan (outer);
		bool threw = false;
		try
		{
			Iterator * const it = top->init ();
			delete it;
		}
		catch (PlanError const & error)
		{
			threw = error.message () != NULL
					&& strstr (error.message (), "row count") != NULL;
		}
		ok = threw && ! top->sortVerified () && ! middle->sortVerified ();
		printf ("witness-nested-inner-fail threw=%d top_verified=%d middle_verified=%d\n",
				threw ? 1 : 0, top->sortVerified () ? 1 : 0,
				middle->sortVerified () ? 1 : 0);
		delete top;
	}
	fflush (stdout);
	finish ("nested_inner_failure_does_not_publish_a_good_summary",
			ok && Record::liveCount () == liveBefore);
} // testNestedInnerFailure

static bool invalidKeyThrows (Plan * const input, int const key)
{
	bool threw = false;
	try
	{
		Plan * const sort = new SortPlan (input, keyList (key));
		delete sort;
	}
	catch (PlanError const & error)
	{
		threw = error.message () != NULL
				&& strstr (error.message (), "invalid sort key") != NULL;
	}
	return threw;
} // invalidKeyThrows

static void testSchemaSurvivesSort ()
{
	TempFile emptyFile ("/tmp/cs764-ims-schema-empty.txt");
	TempFile singleFile ("/tmp/cs764-ims-schema-single.txt");
	bool ok = writeRaw (emptyFile.path, "k\tv\n")
			&& writeRaw (singleFile.path, "k\tv\nq\t1\n");
	int const liveBefore = Record::liveCount ();
	if (ok)
	{
		ok = invalidKeyThrows (new ScanPlan (emptyFile.path), 9)
				&& invalidKeyThrows (new ScanPlan (singleFile.path), 9);
		ScanPlan * const scan = new ScanPlan (singleFile.path);
		SortPlan * const first = new SortPlan (scan, keyList (0));
		ok = ok && first->columnCount () == 2;
		ok = ok && invalidKeyThrows (first, 9);
		ScanPlan * const emptyScan = new ScanPlan (emptyFile.path);
		SortPlan * const emptySorted = new SortPlan (emptyScan, keyList (0));
		ok = ok && emptySorted->columnCount () == 2;
		ok = ok && invalidKeyThrows (emptySorted, 9);
		ScanPlan * const again = new ScanPlan (emptyFile.path);
		WitnessPlan * const mid = witnessedSort (again, keyList (0));
		int const throughWitness = mid->columnCount ();
		ok = ok && throughWitness == 2 && invalidKeyThrows (mid, 9);
		printf ("schema-invalid empty=1 single=1 through_witness=%d\n",
				throughWitness);
	}
	fflush (stdout);
	finish ("invalid_key_rejected_for_empty_and_single_row",
			ok && Record::liveCount () == liveBefore);
} // testSchemaSurvivesSort

static int drainDelete (Iterator * const it)
{
	int count = 0;
	for (;;)
	{
		Record * const row = it->next ();
		if (row == NULL)
			break;
		delete row;
		++ count;
	}
	return count;
} // drainDelete

static bool messageHas (PlanError const & error, char const * const needle)
{
	return error.message () != NULL  &&  strstr (error.message (), needle) != NULL;
} // messageHas

static void testDistinctRowsAndKeys ()
{
	TempFile input ("/tmp/cs764-distinct-rows.txt");
	bool ok = writeRaw (input.path,
			"a\tb\n"
			"01\tx\n"
			"1\tx\n"
			"01\tx\n"
			"\\N\t\\N\n"
			"\\N\t\\N\n"
			"m\tshared-prefix-tail\n"
			"m\tshared-prefix-head\n");
	int const liveBefore = Record::liveCount ();
	if (ok)
	{
		std::vector<int> const keys = keyList (0, 1);
		WitnessPlan * const out = new WitnessPlan (new SortPlan (
				new WitnessPlan (new ScanPlan (input.path)), keys, DISTINCT));
		Iterator * it = NULL;
		SortIterator * sort = NULL;
		try
		{
			it = out->init ();
			WitnessIterator * const top = dynamic_cast <WitnessIterator *> (it);
			sort = top == NULL ? NULL
					: dynamic_cast <SortIterator *> (top->input ());
			uint64_t const sortComparisons = sort == NULL ? 0 : sort->comparisonCount ();
			int const got = drainDelete (it);
			Record * const extra = it->next ();
			delete extra;
			ok = got == 5  &&  extra == NULL  &&  out->sortVerified ()
					&&  top != NULL  &&  top->sortVerified ()
					&&  sort != NULL
					&&  sort->inputCount () == 7
					&&  sort->outputCount () == 5
					&&  sort->removedCount () == 2
					&&  sort->comparisonCount () == sortComparisons
					&&  sort->distinctComparisonCount () > 0;
			printf ("distinct-rows out=%d removed=%lu distinct_cmp=%lu sort_cmp=%lu verified=%d\n",
					got,
					sort == NULL ? 0ul : (unsigned long) sort->removedCount (),
					sort == NULL ? 0ul : (unsigned long) sort->distinctComparisonCount (),
					sort == NULL ? 0ul : (unsigned long) sort->comparisonCount (),
					out->sortVerified () ? 1 : 0);
		}
		catch (PlanError const & error)
		{
			ok = false;
			printf ("distinct-rows error=%s\n", error.message ());
		}
		delete it;
		delete out;

		bool partial = false;
		bool counted = false;
		bool emptyKey = false;
		try
		{
			delete new SortPlan (new ScanPlan (input.path), keyList (0), DISTINCT);
		}
		catch (PlanError const & error)
		{
			partial = messageHas (error, "every column");
		}
		try
		{
			delete new SortPlan (new ScanPlan (input.path), keyList (0, 1), COUNT);
		}
		catch (PlanError const & error)
		{
			counted = messageHas (error, "not implemented");
		}
		TempFile headerOnly ("/tmp/cs764-distinct-empty.txt");
		if (writeRaw (headerOnly.path, "a\tb\n"))
		{
			try
			{
				delete new SortPlan (new ScanPlan (headerOnly.path), keyList (4), DISTINCT);
			}
			catch (PlanError const & error)
			{
				emptyKey = messageHas (error, "invalid sort key");
			}
			WitnessPlan * const emptyOut = new WitnessPlan (new SortPlan (
					new WitnessPlan (new ScanPlan (headerOnly.path)), keyList (0, 1), DISTINCT));
			Iterator * emptyIt = NULL;
			try
			{
				emptyIt = emptyOut->init ();
				ok = ok && drainDelete (emptyIt) == 0 && emptyOut->sortVerified ();
			}
			catch (PlanError const &)
			{
				ok = false;
			}
			delete emptyIt;
			delete emptyOut;
		}
		ok = ok && partial && counted && emptyKey;
	}
	fflush (stdout);
	finish ("distinct_full_row_null_and_rejected_keys",
			ok && Record::liveCount () == liveBefore);
} // testDistinctRowsAndKeys

static bool distinctDefect (char const * const text, SortDefect const defect,
		char const * const needle)
{
	TempFile input ("/tmp/cs764-distinct-defect.txt");
	if ( ! writeRaw (input.path, text))
		return false;
	int const liveBefore = Record::liveCount ();
	SortPlan * sort = new SortPlan (new WitnessPlan (new ScanPlan (input.path)),
			keyList (0, 1), DISTINCT);
	sort->setDefect (defect);
	WitnessPlan * const out = new WitnessPlan (sort);
	Iterator * it = NULL;
	bool threw = false;
	try
	{
		it = out->init ();
		drainDelete (it);
	}
	catch (PlanError const & error)
	{
		threw = messageHas (error, needle);
	}
	bool const verified = out->sortVerified ();
	delete it;
	delete out;
	printf ("distinct-defect %d threw=%d verified=%d live=%d\n",
			(int) defect, threw ? 1 : 0, verified ? 1 : 0, Record::liveCount ());
	return threw && ! verified && Record::liveCount () == liveBefore;
} // distinctDefect

static void testDistinctWitnessNegatives ()
{
	bool const omit = distinctDefect ("k\tv\na\tb\n", SortDistinctOmit, "distinct row count");
	bool const repeat = distinctDefect ("k\tv\na\tb\n", SortDistinctRepeat, "duplicate row");
	bool const mutated = distinctDefect ("k\tv\na\tb\n", SortDistinctMutate, "distinct contents");
	bool const disorder = distinctDefect ("k\tv\na\tb\nm\tb\n", SortDistinctDisorder, "out of order");
	finish ("distinct_witness_rejects_omit_repeat_edit_and_disorder",
			omit && repeat && mutated && disorder);
} // testDistinctWitnessNegatives

class SeqPlan : public Plan
{
public:
	SeqPlan (int const n, bool const unsorted, int const throwAt)
		: _reads (0), _n (n), _unsorted (unsorted), _throwAt (throwAt) {}
	Iterator * init () const;
	int columnCount () const { return 2; }
	int reads () const { return _reads; }
	void resetReads () const { _reads = 0; }
	int n () const { return _n; }
	bool unsorted () const { return _unsorted; }
	int throwAt () const { return _throwAt; }
	mutable int _reads;
private:
	int const _n;
	bool const _unsorted;
	int const _throwAt;
}; // class SeqPlan

class SeqIterator : public Iterator
{
public:
	explicit SeqIterator (SeqPlan const * const plan) : _plan (plan), _i (0) {}
	Record * next ()
	{
		if (_plan->throwAt () >= 0  &&  _i == _plan->throwAt ())
			throw PlanError ("sequence failed");
		if (_i >= _plan->n ())
			return NULL;
		++ _plan->_reads;
		int const value = _plan->unsorted () ? (_plan->n () - _i) : _i;
		char buf [32];
		snprintf (buf, sizeof buf, "r%04d", value);
		std::vector<TsvField> fields;
		TsvField left;
		left.null = false;
		left.text = buf;
		TsvField right;
		right.null = false;
		right.text = "v";
		fields.push_back (left);
		fields.push_back (right);
		++ _i;
		return new Record (std::move (fields));
	}
private:
	SeqPlan const * const _plan;
	int _i;
}; // class SeqIterator

Iterator * SeqPlan::init () const
{
	return new SeqIterator (this);
} // SeqPlan::init

static void testInStreamDoesNotBuffer ()
{
	int const liveBefore = Record::liveCount ();
	bool ok = true;
	SeqPlan * const gen = new SeqPlan (1000, false, -1);
	InStreamPlan * const stream = new InStreamPlan (gen, keyList (0, 1), DISTINCT);
	InStreamIterator * it = NULL;
	try
	{
		it = dynamic_cast <InStreamIterator *> (stream->init ());
		ok = it != NULL;
		for (int i = 0;  ok && i < 5;  ++ i)
		{
			Record * const row = it->next ();
			ok = row != NULL;
			delete row;
			ok = ok && gen->reads () == i + 1 && it->bufferedRows () == 1;
		}
		int const got = 5 + drainDelete (it);
		Record * const extra = it->next ();
		delete extra;
		ok = ok && extra == NULL && got == 1000 && gen->reads () == 1000
				&& it->bufferedRows () == 0
				&& it->inputCount () == 1000 && it->outputCount () == 1000;
		printf ("instream-bound reads_after_5=%d final_reads=%d buffered_end=%d\n",
				5, gen->reads (), (int) it->bufferedRows ());
	}
	catch (PlanError const & error)
	{
		ok = false;
		printf ("instream-bound error=%s\n", error.message ());
	}
	delete it;
	delete stream;

	bool unsorted = false;
	SeqPlan * const backwards = new SeqPlan (4, true, -1);
	InStreamPlan * const bad = new InStreamPlan (backwards, keyList (0, 1), DISTINCT);
	Iterator * badIt = NULL;
	try
	{
		badIt = bad->init ();
		drainDelete (badIt);
	}
	catch (PlanError const & error)
	{
		unsorted = messageHas (error, "not sorted");
	}
	delete badIt;
	delete bad;

	bool cleaned = false;
	SeqPlan * const boomGen = new SeqPlan (10, false, 2);
	InStreamPlan * const boom = new InStreamPlan (boomGen, keyList (0, 1), DISTINCT);
	Iterator * boomIt = NULL;
	try
	{
		boomIt = boom->init ();
		drainDelete (boomIt);
	}
	catch (PlanError const & error)
	{
		cleaned = messageHas (error, "sequence failed");
	}
	delete boomIt;
	delete boom;

	finish ("instream_reads_one_row_at_a_time_and_rejects_unsorted",
			ok && unsorted && cleaned && Record::liveCount () == liveBefore);
} // testInStreamDoesNotBuffer

static void testDistinctThenPlainSort ()
{
	TempFile input ("/tmp/cs764-distinct-chain.txt");
	bool ok = writeRaw (input.path,
			"a\tb\n"
			"b\t1\n"
			"a\tb\n"
			"c\t9\n"
			"b\t1\n");
	int const liveBefore = Record::liveCount ();
	if (ok)
	{
		std::vector<int> const keys = keyList (0, 1);
		WitnessPlan * const distinct = new WitnessPlan (new SortPlan (
				new WitnessPlan (new ScanPlan (input.path)), keys, DISTINCT));
		SortPlan * const plain = new SortPlan (distinct, keys);
		WitnessPlan * const top = new WitnessPlan (plain);
		Iterator * it = NULL;
		try
		{
			it = top->init ();
			int const got = drainDelete (it);
			SortIterator * const outer = dynamic_cast <SortIterator *> (
					dynamic_cast <WitnessIterator *> (it)->input ());
			ok = got == 3 && distinct->sortVerified () && top->sortVerified ()
					&& outer != NULL && outer->inputCount () == 3
					&& outer->comparisonCount () > 0;
			printf ("distinct-chain out=%d inner_verified=%d outer_verified=%d outer_cmp=%lu\n",
					got, distinct->sortVerified () ? 1 : 0, top->sortVerified () ? 1 : 0,
					outer == NULL ? 0ul : (unsigned long) outer->comparisonCount ());
		}
		catch (PlanError const & error)
		{
			ok = false;
			printf ("distinct-chain error=%s\n", error.message ());
		}
		delete it;
		delete top;

		WitnessPlan * const early = new WitnessPlan (new InStreamPlan (
				new WitnessPlan (new SortPlan (new WitnessPlan (new ScanPlan (input.path)), keys)),
				keys, DISTINCT));
		Iterator * partial = NULL;
		try
		{
			partial = early->init ();
			Record * const row = partial->next ();
			delete row;
			ok = ok && row != NULL && ! early->sortVerified ();
		}
		catch (PlanError const &)
		{
			ok = false;
		}
		delete partial;
		delete early;
	}
	fflush (stdout);
	finish ("distinct_witness_feeds_plain_sort",
			ok && Record::liveCount () == liveBefore);
} // testDistinctThenPlainSort

static bool inStreamDefect (char const * const text, InStreamDefect const defect,
		char const * const needle)
{
	TempFile input ("/tmp/cs764-instream-defect.txt");
	if ( ! writeRaw (input.path, text))
		return false;
	int const liveBefore = Record::liveCount ();
	std::vector<int> const keys = keyList (0, 1);
	InStreamPlan * const stream = new InStreamPlan (
			new WitnessPlan (new SortPlan (new WitnessPlan (new ScanPlan (input.path)), keys)),
			keys, DISTINCT);
	stream->setDefect (defect);
	WitnessPlan * const out = new WitnessPlan (stream);
	Iterator * it = NULL;
	bool threw = false;
	try
	{
		it = out->init ();
		drainDelete (it);
	}
	catch (PlanError const & error)
	{
		threw = messageHas (error, needle);
	}
	bool const verified = out->sortVerified ();
	delete it;
	delete out;
	return threw && ! verified && Record::liveCount () == liveBefore;
} // inStreamDefect

static void testDistinctFirstColumnFault ()
{
	char const * const text = "k\tv\nsame\t001\nsame\t002\nsame\t003\n";
	bool const sort = distinctDefect (text, SortDistinctFirstColumn, "distinct row count");
	bool const stream = inStreamDefect (text, InStreamFirstColumn, "distinct row count");
	finish ("distinct_first_column_reducer_is_rejected", sort && stream);
} // testDistinctFirstColumnFault

struct AllocFailGuard
{
	explicit AllocFailGuard (int const site) { Record::armAllocFail (site); }
	~AllocFailGuard () { Record::armAllocFail (Record::AllocFailNone); }
}; // struct AllocFailGuard

static bool writeRepeatedRow (char const * const path, int const width)
{
	FILE * const file = fopen (path, "w");
	if (file == NULL)
		return false;
	if (fputs ("a\tb\n", file) == EOF)
	{
		fclose (file);
		return false;
	}
	for (int i = 0;  i < width;  ++ i)
		if (fputc ('a', file) == EOF)
		{
			fclose (file);
			return false;
		}
	if (fputc ('\t', file) == EOF)
	{
		fclose (file);
		return false;
	}
	for (int i = 0;  i < width;  ++ i)
		if (fputc ('b', file) == EOF)
		{
			fclose (file);
			return false;
		}
	bool const ok = fputc ('\n', file) != EOF  &&  ! ferror (file);
	fclose (file);
	return ok;
} // writeRepeatedRow

static void testDistinctAllocFailReleasesRow ()
{
	TempFile fixed ("/tmp/cs764-distinct-fixed.txt");
	TempFile wide ("/tmp/cs764-distinct-wide.txt");
	bool ok = writeRaw (fixed.path, "abcdefgh")
			&& writeRepeatedRow (wide.path, 600);
	int const liveBefore = Record::liveCount ();

	if (ok)
	{
		InStreamPlan * const stream = new InStreamPlan (
				new ScanPlan (1, 8, fixed.path), keyList (0), DISTINCT);
		WitnessPlan * const wrapped = new WitnessPlan (stream);
		Iterator * it = NULL;
		bool threw = false;
		try
		{
			it = wrapped->init ();
			AllocFailGuard const armed (Record::AllocFailClone);
			it->next ();
		}
		catch (std::bad_alloc const &)
		{
			threw = true;
		}
		catch (PlanError const &)
		{
			threw = false;
		}
		WitnessIterator * const witness = dynamic_cast <WitnessIterator *> (it);
		InStreamIterator * const inner = (witness == NULL) ? NULL
				: dynamic_cast <InStreamIterator *> (witness->input ());
		bool const unfinished = inner != NULL
				&& inner->sortedSummary () != NULL
				&& ! inner->sortedSummary ()->complete
				&& inner->distinctSummary () != NULL
				&& ! inner->distinctSummary ()->complete;
		ok = threw && unfinished && ! wrapped->sortVerified ();
		delete it;
		delete wrapped;
	}

	if (ok)
	{
		SortPlan * const sort = new SortPlan (
				new ScanPlan (wide.path), keyList (0, 1), DISTINCT);
		WitnessPlan * const wrapped = new WitnessPlan (sort);
		Iterator * it = NULL;
		bool threw = false;
		try
		{
			it = wrapped->init ();
			AllocFailGuard const armed (Record::AllocFailSummary);
			it->next ();
		}
		catch (std::bad_alloc const &)
		{
			threw = true;
		}
		catch (PlanError const &)
		{
			threw = false;
		}
		WitnessIterator * const witness = dynamic_cast <WitnessIterator *> (it);
		SortIterator * const inner = (witness == NULL) ? NULL
				: dynamic_cast <SortIterator *> (witness->input ());
		bool const unfinished = inner != NULL
				&& inner->sortedSummary () != NULL
				&& ! inner->sortedSummary ()->complete
				&& inner->distinctSummary () != NULL
				&& ! inner->distinctSummary ()->complete;
		ok = threw && unfinished && ! wrapped->sortVerified ();
		delete it;
		delete wrapped;
	}

	printf ("distinct-alloc-fail live_before=%d live_after=%d\n",
			liveBefore, Record::liveCount ());
	fflush (stdout);
	finish ("distinct_alloc_failure_releases_the_row",
			ok && Record::liveCount () == liveBefore);
} // testDistinctAllocFailReleasesRow

static void testInStreamWitnessAndReuse ()
{
	TempFile input ("/tmp/cs764-instream-reuse.txt");
	bool ok = writeRaw (input.path, "a\tb\nb\tc\na\tb\n");
	int const liveBefore = Record::liveCount ();
	if (ok)
	{
		std::vector<int> const keys = keyList (0, 1);
		InStreamPlan * const stream = new InStreamPlan (
				new WitnessPlan (new SortPlan (new WitnessPlan (new ScanPlan (input.path)), keys)),
				keys, DISTINCT);
		WitnessPlan * const out = new WitnessPlan (stream);
		Iterator * first = NULL;
		Iterator * second = NULL;
		try
		{
			first = out->init ();
			second = out->init ();
			ok = ! out->sortVerified ();
			int const older = drainDelete (first);
			WitnessIterator * const olderWitness = dynamic_cast <WitnessIterator *> (first);
			ok = ok && older == 2 && olderWitness != NULL && olderWitness->sortVerified ()
					&& ! out->sortVerified ();
			int const newer = drainDelete (second);
			ok = ok && newer == 2 && out->sortVerified ();
			ok = ok && second->next () == NULL;
			printf ("instream-reuse older=%d newer=%d verified=%d\n",
					older, newer, out->sortVerified () ? 1 : 0);
		}
		catch (PlanError const & error)
		{
			ok = false;
			printf ("instream-reuse error=%s\n", error.message ());
		}
		delete first;
		delete second;
		delete out;
	}
	bool const omit = inStreamDefect ("k\tv\na\tb\n", InStreamOmit, "distinct row count");
	bool const repeat = inStreamDefect ("k\tv\na\tb\n", InStreamRepeat, "duplicate row");
	bool const mutated = inStreamDefect ("k\tv\na\tb\n", InStreamMutate, "distinct contents");
	bool const disorder = inStreamDefect ("k\tv\na\tb\nm\tz\n", InStreamDisorder, "out of order");
	fflush (stdout);
	finish ("instream_reuse_and_witness_negatives",
			ok && omit && repeat && mutated && disorder
			&& Record::liveCount () == liveBefore);
} // testInStreamWitnessAndReuse

static void testWrappedWriteNextFlushFails ()
{
	TempFile output ("/tmp/cs764-ims-next-wrap.txt");
	int const liveBefore = Record::liveCount ();
	bool completed = true;
	bool writeError = false;
	int got = -1;
	{
		LimitGuard const limit (0);
		Plan * const plan = new NextOnlyPlan (new WritePlan (
				new SortPlan (new ScanPlan (3, 1, NULL)), output.path));
		Iterator * it = NULL;
		try
		{
			it = plan->init ();
			got = consumeByNext (it, & completed, & writeError);
		}
		catch (PlanError const &)
		{
			writeError = false;
		}
		delete it;
		delete plan;
	}
	printf ("write-next-wrapped got=%d completed=%d write_error=%d live_before=%d live_after=%d\n",
			got, completed ? 1 : 0, writeError ? 1 : 0,
			liveBefore, Record::liveCount ());
	fflush (stdout);
	finish ("wrapped_write_next_reports_flush_failure",
			got == 3
			&& ! completed
			&& writeError
			&& Record::liveCount () == liveBefore);
} // testWrappedWriteNextFlushFails

int main ()
{
	testEmpty ();
	testSingle ();
	testHandThree ();
	testFullConsume ();
	testDestroyUntouched ();
	testPartial ();
	testNextAfterEnd ();
	testTwoIterators ();
	testBoomCleansUp ();
	testLoadReallocations ();
	testTsvFieldComparisons ();
	testTsvStableAndWitness ();
	testWitnessNegatives ();
	testWitnessEarlyStop ();
	testTsvErrorsByNext ();
	testWitnessRunsStaySeparate ();
	testWitnessIteratorsInterleaved ();
	testOlderIteratorDoesNotVerifyNewer ();
	testWitnessFailureDoesNotStick ();
	testNestedWitness ();
	testNestedInnerFailure ();
	testSchemaSurvivesSort ();
	testWriteByNextOnly ();
	testWriteNextFlushFails ();
	testWrappedWriteNextFlushFails ();
	testWriteOpenCleansChild ();
	testWriteLimitReleasesRecords ();
	testDirectoryAndReadStatus ();
	testDistinctRowsAndKeys ();
	testDistinctWitnessNegatives ();
	testInStreamDoesNotBuffer ();
	testDistinctThenPlainSort ();
	testDistinctFirstColumnFault ();
	testDistinctAllocFailReleasesRow ();
	testInStreamWitnessAndReuse ();

	printf ("iterator-tests cases=%d failed=%d\n", g_cases, g_failed);
	return g_failed == 0 ? 0 : 1;
} // main
