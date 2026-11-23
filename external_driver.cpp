#include <dirent.h>
#include <signal.h>
#include <unistd.h>
#include <new>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>

#include <string>
#include <vector>

#include <MemHierarchy.h>
#include "Record.h"
#include "RunStore.h"
#include "InStream.h"
#include "MergeJoin.h"
#include "Scan.h"
#include "Sort.h"
#include "Witness.h"

// Forwards every row and the schema. peekNext stays the default Unknown,
// including at EOF, so a join cannot learn the next row's size.
class OpaquePlan : public Plan
{
public:
	explicit OpaquePlan (Plan * const input) : _input (input) {}
	~OpaquePlan () { delete _input; }
	Iterator * init () const;
	int columnCount () const { return _input == NULL ? -1 : _input->columnCount (); }
private:
	Plan * const _input;
};

class OpaqueIterator : public Iterator
{
public:
	explicit OpaqueIterator (Iterator * const input) : _input (input) {}
	~OpaqueIterator () { delete _input; }
	Record * next () { return _input->next (); }
private:
	Iterator * const _input;
};

Iterator * OpaquePlan::init () const
{
	Iterator * const child = _input->init ();
	try
	{
		return new OpaqueIterator (child);
	}
	catch (...)
	{
		delete child;
		throw;
	}
} // OpaquePlan::init

// peekNext(0) is NeedRoom. A wider room then reports the child size, or
// stays Unknown when the source still cannot say.
class RoomPlan : public Plan
{
public:
	RoomPlan (Plan * const input, bool const stayUnknown)
		: _input (input), _stayUnknown (stayUnknown) {}
	~RoomPlan () { delete _input; }
	Iterator * init () const;
	int columnCount () const { return _input == NULL ? -1 : _input->columnCount (); }
private:
	Plan * const _input;
	bool const _stayUnknown;
};

class RoomIterator : public Iterator
{
public:
	RoomIterator (Iterator * const input, bool const stayUnknown)
		: _input (input), _stayUnknown (stayUnknown) {}
	~RoomIterator () { delete _input; }
	Record * next () { return _input->next (); }
	InputPeek peekNext (uint64_t const room)
	{
		if (room == 0)
			return InputPeek::needRoom ();
		if (_stayUnknown)
			return InputPeek::unknown ();
		return _input->peekNext (room);
	}
private:
	Iterator * const _input;
	bool const _stayUnknown;
};

Iterator * RoomPlan::init () const
{
	Iterator * const child = _input->init ();
	try
	{
		return new RoomIterator (child, _stayUnknown);
	}
	catch (...)
	{
		delete child;
		throw;
	}
} // RoomPlan::init

// Throws from init, from the first next(), or after `succeed` successful
// next() calls. A later next() keeps throwing; it does not start working.
class BoomPlan : public Plan
{
public:
	BoomPlan (Plan * const input, bool const atInit, int const succeed)
		: _input (input), _atInit (atInit), _succeed (succeed) {}
	~BoomPlan () { delete _input; }
	Iterator * init () const;
	int columnCount () const { return _input == NULL ? -1 : _input->columnCount (); }
private:
	Plan * const _input;
	bool const _atInit;
	int const _succeed;
};

class BoomIterator : public Iterator
{
public:
	BoomIterator (Iterator * const input, int const succeed)
		: _input (input), _succeed (succeed), _seen (0) {}
	~BoomIterator () { delete _input; }
	Record * next ()
	{
		if (_seen < _succeed)
		{
			++ _seen;
			return _input->next ();
		}
		throw PlanError ("child next failed");
	}
private:
	Iterator * const _input;
	int const _succeed;
	int _seen;
};

class EmptyUnknownIterator : public Iterator
{
public:
	Record * next () { return NULL; }
};

class EmptyUnknownPlan : public Plan
{
public:
	EmptyUnknownPlan () {}
	Iterator * init () const { return new EmptyUnknownIterator (); }
	int columnCount () const { return -1; }
};

Iterator * BoomPlan::init () const
{
	if (_atInit)
		throw PlanError ("child init failed");
	Iterator * const child = _input->init ();
	try
	{
		return new BoomIterator (child, _succeed);
	}
	catch (...)
	{
		delete child;
		throw;
	}
} // BoomPlan::init

// Independent new/new[] counter. AddressSanitizer replaces operator new, so
// the counter is compiled out of sanitized builds and those runs report
// alloc_tracked=0. Phase 4 is the SortIterator or ScanIterator object. That
// allocation is recorded for its lifetime and is never added to the working
// set, so a ScanIterator destroyed before the output phase is not subtracted
// from a later peak. A peek leaves phase 0 and does not adopt: Scan may
// hold only the next row, and only when that row's accounted size fits in
// the room Sort offered. next() leaves phase 2 and adopts that row, including
// one the sort has not committed yet. Bytes freed before the call returns
// (the TSV line) stay with Scan. A witness clone is phase 3 and is not
// adopted. malloc inside FILE is not an operator-new request.
#if defined(__has_feature)
#  if __has_feature(address_sanitizer)
#    define CS764_NO_ALLOC_TRACK 1
#  endif
#endif
#ifdef __SANITIZE_ADDRESS__
#  define CS764_NO_ALLOC_TRACK 1
#endif

#ifndef CS764_NO_ALLOC_TRACK
struct AllocSlot
{
	void * pointer;
	size_t bytes;
	int phase;
};

static AllocSlot * g_slots = NULL;
static size_t g_slotCount = 0;
static size_t g_slotCap = 0;
static size_t g_sortLive = 0;
static size_t g_sortPeak = 0;
static size_t g_joinLive = 0;
static size_t g_joinPeak = 0;
static int g_phase = 0;
static bool g_tracking = false;

extern "C" void (* cs764_alloc_phase_hook) (int);
extern "C" void (* cs764_transfer_owned) (void *);

static void transferOwned (void * const pointer)
{
	if ( ! g_tracking  ||  pointer == NULL)
		return;
	for (size_t i = 0;  i < g_slotCount;  ++ i)
	{
		if (g_slots [i].pointer != pointer)
			continue;
		// Already in the join set. A second visit of the same block is a no-op.
		if (g_slots [i].phase == 6)
			return;
		// Phase 0 is the sort set. Every other phase was not counted: phase 7
		// is scratch inside a child of the join, freed before return or moved
		// here with the record the join now holds.
		if (g_slots [i].phase == 0)
			g_sortLive -= g_slots [i].bytes;
		g_slots [i].phase = 6;
		g_joinLive += g_slots [i].bytes;
		if (g_joinLive > g_joinPeak)
			g_joinPeak = g_joinLive;
		return;
	}
} // transferOwned

static void adoptChildAllocations ()
{
	for (size_t i = 0;  i < g_slotCount;  ++ i)
	{
		if (g_slots [i].phase != 1)
			continue;
		g_slots [i].phase = 0;
		g_sortLive += g_slots [i].bytes;
	}
	if (g_sortLive > g_sortPeak)
		g_sortPeak = g_sortLive;
} // adoptChildAllocations

extern "C" void cs764_note_alloc_phase (int const phase)
{
	if ( ! g_tracking)
		return;
	// 2 is next() returning the record Sort now owns. 0 is a peek: the
	// child keeps any prefetch. 3 is a witness copy and is never adopted.
	if (g_phase == 1  &&  phase == 2)
		adoptChildAllocations ();
	if (phase == 2)
		g_phase = 0;
	else
		g_phase = phase;
} // cs764_note_alloc_phase

static void trackAdd (void * const pointer, size_t const bytes)
{
	if ( ! g_tracking  ||  pointer == NULL)
		return;
	if (g_slotCount == g_slotCap)
	{
		size_t const cap = (g_slotCap == 0) ? 1024 : g_slotCap * 2;
		AllocSlot * const grown = (AllocSlot *) realloc (g_slots, cap * sizeof (AllocSlot));
		if (grown == NULL)
			return;
		g_slots = grown;
		g_slotCap = cap;
	}
	g_slots [g_slotCount].pointer = pointer;
	g_slots [g_slotCount].bytes = bytes;
	g_slots [g_slotCount].phase = g_phase;
	++ g_slotCount;
	// Phase 6 is one MergeJoinIterator's working set. Phase 5 is the join
	// object itself and is not counted. Phase 0 remains the sort working set.
	if (g_phase == 6)
	{
		g_joinLive += bytes;
		if (g_joinLive > g_joinPeak)
			g_joinPeak = g_joinLive;
		return;
	}
	if (g_phase != 0)
		return;
	g_sortLive += bytes;
	if (g_sortLive > g_sortPeak)
		g_sortPeak = g_sortLive;
} // trackAdd

static void trackRemove (void * const pointer)
{
	if ( ! g_tracking  ||  pointer == NULL)
		return;
	for (size_t i = 0;  i < g_slotCount;  ++ i)
	{
		if (g_slots [i].pointer != pointer)
			continue;
		if (g_slots [i].phase == 0)
			g_sortLive -= g_slots [i].bytes;
		else if (g_slots [i].phase == 6)
			g_joinLive -= g_slots [i].bytes;
		g_slots [i] = g_slots [g_slotCount - 1];
		-- g_slotCount;
		return;
	}
} // trackRemove

void * operator new (std::size_t bytes)
{
	if (bytes == 0)
		bytes = 1;
	void * const pointer = malloc (bytes);
	if (pointer == NULL)
		throw std::bad_alloc ();
	trackAdd (pointer, bytes);
	return pointer;
} // operator new

void * operator new [] (std::size_t bytes)
{
	return operator new (bytes);
} // operator new[]

void operator delete (void * const pointer) noexcept
{
	trackRemove (pointer);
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

static void allocStart ()
{
	g_tracking = true;
	g_sortLive = 0;
	g_sortPeak = 0;
	g_joinLive = 0;
	g_joinPeak = 0;
	g_slotCount = 0;
	g_phase = 0;
	cs764_alloc_phase_hook = cs764_note_alloc_phase;
	cs764_transfer_owned = transferOwned;
} // allocStart

static int allocTracked ()
{
	return 1;
} // allocTracked

static unsigned long long allocWorkingPeak ()
{
	// g_sortPeak is already the working set. Operator objects were tagged
	// phase 4 when allocated and were never added, including ones freed
	// before this peak.
	unsigned long long const peak = (unsigned long long) g_sortPeak;
	g_tracking = false;
	g_phase = 0;
	cs764_alloc_phase_hook = NULL;
	cs764_transfer_owned = NULL;
	return peak;
} // allocWorkingPeak

static unsigned long long joinAllocPeak ()
{
	return (unsigned long long) g_joinPeak;
} // joinAllocPeak
#else
static void allocStart () {}
static int allocTracked () { return 0; }
static unsigned long long allocWorkingPeak () { return 0; }
static unsigned long long joinAllocPeak () { return 0; }
#endif

static int tempDirs ()
{
	DIR * const dir = opendir ("/tmp");
	if (dir == NULL)
		return -1;
	int count = 0;
	while (dirent * ent = readdir (dir))
	{
		if (ent->d_type == DT_DIR
				&& (strncmp (ent->d_name, "cs764-exsort-", 13) == 0
					|| strncmp (ent->d_name, "cs764-join-", 11) == 0))
			++ count;
	}
	closedir (dir);
	return count;
} // tempDirs

static int fail (char const * const message)
{
	printf ("ERROR %s\n", message != NULL ? message : "failure");
	printf ("TEMPS %d\n", tempDirs ());
	fflush (stdout);
	return 1;
} // fail

static std::vector<int> parseKeys (char const * const text)
{
	std::vector<int> keys;
	if (text == NULL  ||  text [0] == '\0')
		throw PlanError ("missing keys");
	size_t start = 0;
	for (size_t i = 0;  ;  ++ i)
	{
		bool const end = text [i] == '\0';
		if ( ! end  &&  text [i] != ',')
			continue;
		if (i == start)
			throw PlanError ("empty key");
		int value = 0;
		for (size_t j = start;  j < i;  ++ j)
		{
			if (text [j] < '0'  ||  text [j] > '9')
				throw PlanError ("bad key");
			value = value * 10 + (text [j] - '0');
		}
		keys.push_back (value);
		if (end)
			break;
		start = i + 1;
	}
	return keys;
} // parseKeys

static void drainFixed (Iterator & it, char const * const outputPath)
{
	FILE * const out = fopen (outputPath, "wb");
	if (out == NULL)
		throw PlanError ("cannot write output file");
	try
	{
		for (;;)
		{
			Record * const row = it.next ();
			if (row == NULL)
				break;
			bool const ok = row->write (out);
			delete row;
			if ( ! ok)
			{
				fclose (out);
				throw PlanError ("cannot write output file");
			}
		}
		if (fclose (out) != 0)
			throw PlanError ("cannot write output file");
	}
	catch (...)
	{
		throw;
	}
} // drainFixed

static int sortFixed (char const * const input, char const * const output,
		unsigned long const count, unsigned const size, bool const witness)
{
	int const liveBefore = Record::liveCount ();
	int const tempsBefore = tempDirs ();
	Plan * plan = NULL;
	Iterator * it = NULL;
	try
	{
		Plan * const scan = new ScanPlan ((RowCount) count, (RowSize) size, input);
		if (witness)
		{
			plan = new WitnessPlan (new SortPlan (new WitnessPlan (scan)));
			it = plan->init ();
			drainFixed (* it, output);
			WitnessPlan * const top = dynamic_cast <WitnessPlan *> (plan);
			WitnessIterator * const topIt = dynamic_cast <WitnessIterator *> (it);
			bool const verified = top != NULL  &&  top->sortVerified ()
					&& topIt != NULL  &&  topIt->sortVerified ();
			delete it;
			it = NULL;
			delete plan;
			plan = NULL;
			if ( ! verified)
				return fail ("witness did not verify");
			if (Record::liveCount () != liveBefore  ||  tempDirs () != tempsBefore)
				return fail ("cleanup failed");
			printf ("RESULT verified=1 temps=%d live=%d\n", tempDirs (),
					Record::liveCount ());
			fflush (stdout);
			return 0;
		}

		plan = new SortPlan (scan);
		allocStart ();
		it = plan->init ();
		SortIterator * const sort = dynamic_cast <SortIterator *> (it);
		if (sort == NULL)
			throw PlanError ("sort iterator missing");
		drainFixed (* it, output);
		unsigned long long runs = sort->initialRunCount ();
		unsigned long long rounds = sort->mergeRoundCount ();
		unsigned long long fan = sort->fanIn ();
		unsigned long long fanLimit = sort->fanInLimit ();
		unsigned long long wrote = sort->tempBytesWritten ();
		unsigned long long read = sort->tempBytesRead ();
		unsigned long long peak = sort->peakAccountedBytes ();
		unsigned long long budget = sort->memoryBudget ();
		unsigned long long runCmp = sort->runGenerationComparisons ();
		unsigned long long mergeCmp = sort->mergeComparisons ();
		unsigned long long inCount = sort->inputCount ();
		unsigned long long outCount = sort->outputCount ();
		int const tracked = allocTracked ();
		unsigned long long const allocPeak = allocWorkingPeak ();
		delete it;
		it = NULL;
		delete plan;
		plan = NULL;
		if (Record::liveCount () != liveBefore  ||  tempDirs () != tempsBefore)
			return fail ("cleanup failed");
		printf ("RESULT runs=%llu rounds=%llu fan_in=%llu fan_in_limit=%llu "
				"write_bytes=%llu read_bytes=%llu peak=%llu budget=%llu "
				"run_comparisons=%llu merge_comparisons=%llu input=%llu output=%llu "
				"verified=0 temps=%d alloc_tracked=%d alloc_peak=%llu\n",
				runs, rounds, fan, fanLimit, wrote, read, peak, budget,
				runCmp, mergeCmp, inCount, outCount, tempDirs (),
				tracked, allocPeak);
		fflush (stdout);
		return 0;
	}
	catch (PlanError const & error)
	{
		delete it;
		delete plan;
		if (Record::liveCount () != liveBefore)
			return fail ("cleanup failed");
		return fail (error.message ());
	}
} // sortFixed

enum TsvQuery { TsvSort, TsvDistinct, TsvInStream, TsvCount, TsvInCount };

static int sortTsv (char const * const input, char const * const output,
		char const * const keysText, TsvQuery const query,
		bool const witness, bool const measure, int const counted = ALL_ROWS)
{
	int const liveBefore = Record::liveCount ();
	int const tempsBefore = tempDirs ();
	Plan * plan = NULL;
	Iterator * it = NULL;
	try
	{
		std::vector<int> const keys = parseKeys (keysText);
		Plan * const scan = new ScanPlan (input);
		if (query == TsvInStream)
		{
			Plan * const sorted = new WitnessPlan (new SortPlan (
					new WitnessPlan (scan), keys));
			Plan * const stream = new InStreamPlan (sorted, keys, DISTINCT);
			plan = witness ? new WitnessPlan (stream) : stream;
		}
		else if (query == TsvInCount)
		{
			Plan * const sorted = new WitnessPlan (new SortPlan (
					new WitnessPlan (scan), keys));
			Plan * const stream = new InStreamPlan (sorted, keys, COUNT, counted);
			plan = witness ? new WitnessPlan (stream) : stream;
		}
		else if (query == TsvCount)
		{
			if (witness)
				plan = new WitnessPlan (new SortPlan (new WitnessPlan (scan), keys, COUNT, counted));
			else if (measure)
				plan = new SortPlan (scan, keys, COUNT, counted);
			else
				plan = new SortPlan (new WitnessPlan (scan), keys, COUNT, counted);
		}
		else if (query == TsvDistinct)
		{
			if (witness)
				plan = new WitnessPlan (new SortPlan (new WitnessPlan (scan), keys, DISTINCT));
			else if (measure)
				plan = new SortPlan (scan, keys, DISTINCT);
			else
				plan = new SortPlan (new WitnessPlan (scan), keys, DISTINCT);
		}
		else if (witness)
			plan = new WitnessPlan (new SortPlan (new WitnessPlan (scan), keys));
		else if (measure)
			plan = new SortPlan (scan, keys);
		else
			plan = new SortPlan (new WitnessPlan (scan), keys);
		// Plans exist before tracking starts, so their allocations are not
		// part of the sort's working set. The measurement path has no
		// witness: a witness keeps rows of its own after next() returns.
		if (measure)
			allocStart ();
		it = plan->init ();
		drainFixed (* it, output);
		int verified = 0;
		if (witness)
		{
			WitnessPlan * const top = dynamic_cast <WitnessPlan *> (plan);
			WitnessIterator * const topIt = dynamic_cast <WitnessIterator *> (it);
			verified = top != NULL  &&  top->sortVerified ()
					&& topIt != NULL  &&  topIt->sortVerified ();
			if ( ! verified)
			{
				delete it;
				delete plan;
				return fail ("witness did not verify");
			}
		}
		SortIterator * sort = dynamic_cast <SortIterator *> (it);
		InStreamIterator * stream = dynamic_cast <InStreamIterator *> (it);
		if (witness)
		{
			WitnessIterator * const top = dynamic_cast <WitnessIterator *> (it);
			if (top != NULL)
			{
				sort = dynamic_cast <SortIterator *> (top->input ());
				stream = dynamic_cast <InStreamIterator *> (top->input ());
			}
		}
		if (stream != NULL)
		{
			WitnessIterator * const mid = dynamic_cast <WitnessIterator *> (stream->input ());
			if (mid != NULL)
				sort = dynamic_cast <SortIterator *> (mid->input ());
		}
		if (sort == NULL)
			throw PlanError ("sort iterator missing");
		unsigned long long runs = 0, rounds = 0, fan = 0, fanLimit = 0;
		unsigned long long wrote = 0, read = 0, peak = 0, budget = 0;
		unsigned long long runCmp = 0, mergeCmp = 0, inCount = 0, outCount = 0;
		unsigned long long loadCalls = 0;
		if (sort != NULL)
		{
			loadCalls = sort->loadAccountedCalls ();
			runs = sort->initialRunCount ();
			rounds = sort->mergeRoundCount ();
			fan = sort->fanIn ();
			fanLimit = sort->fanInLimit ();
			wrote = sort->tempBytesWritten ();
			read = sort->tempBytesRead ();
			peak = sort->peakAccountedBytes ();
			budget = sort->memoryBudget ();
			runCmp = sort->runGenerationComparisons ();
			mergeCmp = sort->mergeComparisons ();
			inCount = sort->inputCount ();
			outCount = sort->outputCount ();
			if (stream != NULL)
				outCount = stream->outputCount ();
		}
		int const tracked = measure ? allocTracked () : 0;
		unsigned long long const allocPeak = measure ? allocWorkingPeak () : 0;
		delete it;
		it = NULL;
		delete plan;
		plan = NULL;
		if (Record::liveCount () != liveBefore  ||  tempDirs () != tempsBefore)
			return fail ("cleanup failed");
		if (sort != NULL  &&  measure)
			printf ("RESULT runs=%llu rounds=%llu fan_in=%llu fan_in_limit=%llu "
					"write_bytes=%llu read_bytes=%llu peak=%llu budget=%llu "
					"run_comparisons=%llu merge_comparisons=%llu input=%llu output=%llu "
					"verified=%d temps=%d alloc_tracked=%d alloc_peak=%llu load_calls=%llu\n",
					runs, rounds, fan, fanLimit, wrote, read, peak, budget,
					runCmp, mergeCmp, inCount, outCount, verified, tempDirs (),
					tracked, allocPeak, loadCalls);
		else if (sort != NULL)
			printf ("RESULT runs=%llu rounds=%llu fan_in=%llu fan_in_limit=%llu "
					"write_bytes=%llu read_bytes=%llu peak=%llu budget=%llu "
					"run_comparisons=%llu merge_comparisons=%llu input=%llu output=%llu "
					"verified=%d temps=%d load_calls=%llu\n",
					runs, rounds, fan, fanLimit, wrote, read, peak, budget,
					runCmp, mergeCmp, inCount, outCount, verified, tempDirs (),
					loadCalls);
		else
			printf ("RESULT verified=%d temps=%d\n", verified, tempDirs ());
		fflush (stdout);
		return 0;
	}
	catch (PlanError const & error)
	{
		delete it;
		delete plan;
		if (Record::liveCount () != liveBefore)
			return fail ("cleanup failed");
		return fail (error.message ());
	}
} // sortTsv

static int roundTrip ()
{
	char path [] = "/tmp/cs764-exsort-roundtrip-XXXXXX";
	int const fd = mkstemp (path);
	if (fd < 0)
		return fail ("cannot create sort temporary directory");
	close (fd);
	try
	{
		{
			RunWriter writer (path, false, 4, 1);
			Record fixed (4);
			memcpy (fixed.fixedData (), "abcd", 4);
			writer.write (fixed);
			Record fixed2 (4);
			memcpy (fixed2.fixedData (), "wxyz", 4);
			writer.write (fixed2);
			writer.finish ();
		}
		{
			RunReader reader (path);
			Record * first = reader.next ();
			Record * second = reader.next ();
			Record * end = reader.next ();
			bool ok = first != NULL  &&  second != NULL  &&  end == NULL
					&& memcmp (first->fixedBytes (), "abcd", 4) == 0
					&& memcmp (second->fixedBytes (), "wxyz", 4) == 0;
			delete first;
			delete second;
			if ( ! ok)
			{
				unlink (path);
				return fail ("fixed round trip mismatch");
			}
		}
		unlink (path);

		std::vector<TsvField> fields (3);
		fields [0].null = true;
		fields [1].null = false;
		fields [1].text = "hi";
		fields [2].null = false;
		fields [2].text = std::string (40, 'Q');
		{
			RunWriter writer (path, true, 0, 3);
			Record row (fields);
			std::vector<TsvField> other (3);
			other [0].null = false;
			other [0].text = "a";
			other [1].null = true;
			other [2].null = false;
			other [2].text = "z";
			Record row2 (other);
			writer.write (row);
			writer.write (row2);
			writer.finish ();
		}
		{
			RunReader reader (path);
			Record * first = reader.next ();
			Record * second = reader.next ();
			Record * end = reader.next ();
			std::string encoded;
			std::string expect;
			Record original (fields);
			original.encode (expect);
			bool ok = first != NULL  &&  second != NULL  &&  end == NULL;
			if (ok)
			{
				first->encode (encoded);
				ok = encoded == expect  &&  second->tsvFields () [1].null
						&& second->tsvFields () [0].text == "a";
			}
			delete first;
			delete second;
			unlink (path);
			if ( ! ok)
				return fail ("tsv round trip mismatch");
		}
		printf ("RESULT roundtrip=1 temps=%d\n", tempDirs ());
		fflush (stdout);
		return 0;
	}
	catch (PlanError const & error)
	{
		unlink (path);
		return fail (error.message ());
	}
} // roundTrip

static int corrupt ()
{
	char path [] = "/tmp/cs764-exsort-corrupt-XXXXXX";
	int const fd = mkstemp (path);
	if (fd < 0)
		return fail ("cannot create sort temporary directory");
	close (fd);
	try
	{
		{
			RunWriter writer (path, false, 3, 1);
			Record row (3);
			memcpy (row.fixedData (), "abc", 3);
			writer.write (row);
			writer.finish ();
		}
		FILE * const file = fopen (path, "ab");
		if (file == NULL)
			throw PlanError ("cannot write run");
		if (ftruncate (fileno (file), 20) != 0)
		{
			fclose (file);
			throw PlanError ("cannot write run");
		}
		fclose (file);
		bool truncated = false;
		try
		{
			RunReader reader (path);
			Record * row = reader.next ();
			delete row;
		}
		catch (PlanError const & error)
		{
			truncated = error.message () != NULL
					&& (strstr (error.message (), "truncated") != NULL
						|| strstr (error.message (), "corrupt") != NULL);
		}
		FILE * const magic = fopen (path, "r+b");
		if (magic == NULL)
			throw PlanError ("cannot write run");
		if (fputc ('X', magic) == EOF)
		{
			fclose (magic);
			throw PlanError ("cannot write run");
		}
		fclose (magic);
		bool badMagic = false;
		try
		{
			RunReader reader (path);
			delete reader.next ();
		}
		catch (PlanError const & error)
		{
			badMagic = error.message () != NULL
					&& strstr (error.message (), "corrupt") != NULL;
		}
		unlink (path);
		if ( ! truncated  ||  ! badMagic)
			return fail ("corrupt run was accepted");
		printf ("RESULT corrupt=1 temps=%d\n", tempDirs ());
		fflush (stdout);
		return 0;
	}
	catch (PlanError const & error)
	{
		unlink (path);
		return fail (error.message ());
	}
} // corrupt

static int earlyStop (char const * const input, unsigned long const count,
		unsigned const size)
{
	int const liveBefore = Record::liveCount ();
	int const tempsBefore = tempDirs ();
	Plan * plan = new SortPlan (new ScanPlan ((RowCount) count, (RowSize) size, input));
	Iterator * it = NULL;
	try
	{
		it = plan->init ();
		int const during = tempDirs ();
		Record * const row = it->next ();
		delete row;
		delete it;
		it = NULL;
		delete plan;
		plan = NULL;
		if (during <= tempsBefore)
			return fail ("temporary run was not created");
		if (tempDirs () != tempsBefore  ||  Record::liveCount () != liveBefore)
			return fail ("cleanup failed");
		printf ("RESULT early=1 temps=%d\n", tempDirs ());
		fflush (stdout);
		return 0;
	}
	catch (PlanError const & error)
	{
		delete it;
		delete plan;
		return fail (error.message ());
	}
} // earlyStop

static int repeatAndInterleave (char const * const input, unsigned long const count,
		unsigned const size)
{
	int const liveBefore = Record::liveCount ();
	int const tempsBefore = tempDirs ();
	Plan * const plan = new SortPlan (new ScanPlan ((RowCount) count,
			(RowSize) size, input));
	Iterator * first = NULL;
	Iterator * second = NULL;
	try
	{
		first = plan->init ();
		delete first;
		first = NULL;
		first = plan->init ();
		second = plan->init ();
		for (;;)
		{
			Record * const left = first->next ();
			Record * const right = second->next ();
			if (left == NULL  &&  right == NULL)
				break;
			delete left;
			delete right;
		}
		SortIterator * const older = dynamic_cast <SortIterator *> (first);
		SortIterator * const newer = dynamic_cast <SortIterator *> (second);
		bool const ok = older != NULL  &&  newer != NULL
				&& older->inputCount () == count
				&& newer->inputCount () == count
				&& older->producedCount () == count
				&& newer->producedCount () == count;
		delete second;
		delete first;
		delete plan;
		if ( ! ok  ||  tempDirs () != tempsBefore
				||  Record::liveCount () != liveBefore)
			return fail ("interleaved runs failed");
		printf ("RESULT repeat=1 temps=%d\n", tempDirs ());
		fflush (stdout);
		return 0;
	}
	catch (PlanError const & error)
	{
		delete second;
		delete first;
		delete plan;
		return fail (error.message ());
	}
} // repeatAndInterleave

static int writeFail (char const * const input, unsigned long const count,
		unsigned const size)
{
	signal (SIGXFSZ, SIG_IGN);
	struct rlimit limit;
	limit.rlim_cur = 0;
	limit.rlim_max = 0;
	if (setrlimit (RLIMIT_FSIZE, & limit) != 0)
		return fail ("cannot set file size limit");
	char const * const output = "/tmp/cs764-write-fail-out.txt";
	int const status = sortFixed (input, output, count, size, false);
	unlink (output);
	return status;
} // writeFail

static int probe ()
{
	Record fixed (8);
	std::vector<TsvField> fields (2);
	fields [0].null = true;
	fields [1].null = true;
	Record nulls (fields);
	printf ("PROBE budget=%llu page=%llu fixed8=%llu nulls=%llu record=%llu\n",
			(unsigned long long) MEMORY_SIZE,
			(unsigned long long) HDD_PAGE_SIZE,
			(unsigned long long) fixed.accountedBytes (),
			(unsigned long long) nulls.accountedBytes (),
			(unsigned long long) sizeof (Record));
	fflush (stdout);
	return 0;
} // probe

extern "C" int cs764_join_fault;
extern "C" int cs764_join_io_fault;
extern "C" void (* cs764_before_join_dir_assign) ();
extern "C" void (* cs764_before_join_output) ();

static void joinDirAssignThrows ()
{
	throw std::bad_alloc ();
} // joinDirAssignThrows

static int g_outputSkip = 0;

static void joinOutputThrows ()
{
	if (g_outputSkip > 0)
	{
		-- g_outputSkip;
		return;
	}
	throw std::bad_alloc ();
} // joinOutputThrows

static void clearJoinHooks ()
{
	cs764_join_fault = 0;
	cs764_join_io_fault = 0;
	cs764_before_join_dir_assign = NULL;
	cs764_before_join_output = NULL;
	g_outputSkip = 0;
} // clearJoinHooks

static uint64_t sortRuns (Iterator * const input)
{
	WitnessIterator * const witness = dynamic_cast <WitnessIterator *> (input);
	Iterator * const inner = witness != NULL ? witness->input () : input;
	SortIterator * const sort = dynamic_cast <SortIterator *> (inner);
	return sort != NULL ? sort->initialRunCount () : 0;
} // sortRuns

static JoinType parseJoinType (char const * const text)
{
	if (text == NULL  ||  strcmp (text, "inner") == 0)
		return INNER;
	if (strcmp (text, "left") == 0)
		return LEFT_OUTER;
	if (strcmp (text, "right") == 0)
		return RIGHT_OUTER;
	if (strcmp (text, "full") == 0)
		return FULL_OUTER;
	if (strcmp (text, "semi") == 0  ||  strcmp (text, "left-semi") == 0)
		return LEFT_SEMI;
	if (strcmp (text, "right-semi") == 0)
		return RIGHT_SEMI;
	if (strcmp (text, "left-anti") == 0)
		return LEFT_ANTI;
	if (strcmp (text, "right-anti") == 0)
		return RIGHT_ANTI;
	throw PlanError ("unknown join type");
} // parseJoinType

static char const * joinTypeName (JoinType const kind)
{
	if (kind == INNER)
		return "inner";
	if (kind == LEFT_OUTER)
		return "left";
	if (kind == RIGHT_OUTER)
		return "right";
	if (kind == FULL_OUTER)
		return "full";
	if (kind == LEFT_SEMI)
		return "left-semi";
	if (kind == RIGHT_SEMI)
		return "right-semi";
	if (kind == LEFT_ANTI)
		return "left-anti";
	if (kind == RIGHT_ANTI)
		return "right-anti";
	return "unknown";
} // joinTypeName

static char const * childPointName (bool const atInit, int const succeed)
{
	if (atInit)
		return "init";
	if (succeed <= 0)
		return "next";
	return "next-after";
} // childPointName

// Printed before the iterator is deleted. A second next() must keep failing.
static void reportChildFailure (JoinType const kind, int const boomSide,
		bool const boomInit, int const boomSucceed, unsigned const rows,
		WitnessPlan * const wrapped, Iterator * const it)
{
	char const * const side = boomSide == 1 ? "left" : "right";
	printf ("CHILD kind=%s side=%s point=%s rows=%u\n",
			joinTypeName (kind), side,
			childPointName (boomInit, boomSucceed), rows);
	WitnessIterator * const outer = dynamic_cast <WitnessIterator *> (it);
	MergeJoinIterator * const join = outer == NULL ? NULL
			: dynamic_cast <MergeJoinIterator *> (outer->input ());
	WitnessRun const * const summary = join == NULL ? NULL : join->expectedPairs ();
	if (summary == NULL)
		printf ("SUMMARY present=0\n");
	else
		printf ("SUMMARY present=1 failed=%d complete=%d\n",
				summary->failed ? 1 : 0, summary->complete ? 1 : 0);
	int const iterVerified = outer != NULL && outer->sortVerified () ? 1 : 0;
	int const planVerified = wrapped != NULL && wrapped->sortVerified () ? 1 : 0;
	printf ("VERIFIED iterator=%d plan=%d\n", iterVerified, planVerified);
	if (it != NULL  &&  ! boomInit)
	{
		int threw = 0;
		try
		{
			Record * const again = it->next ();
			delete again;
		}
		catch (...)
		{
			threw = 1;
		}
		printf ("RECOVER threw=%d\n", threw);
	}
	fflush (stdout);
} // reportChildFailure

static int joinTsv (char const * const leftPath, char const * const rightPath,
		char const * const outPath, char const * const leftKeys,
		char const * const rightKeys, bool const sorted, bool const alloc,
		unsigned const limit, int const fault, int const ioFault, bool const dirFail,
		bool const outputFail, char const * const opaque, JoinType const kind,
		int const boomSide, bool const boomInit, int const downstream = 0,
		char const * const downKeys = NULL, int const boomSucceed = 0)
{
	cs764_join_fault = fault;
	cs764_join_io_fault = ioFault;
	cs764_before_join_dir_assign = dirFail ? joinDirAssignThrows : NULL;
	cs764_before_join_output = outputFail ? joinOutputThrows : NULL;
	bool opaqueLeft = false;
	bool opaqueRight = false;
	bool unknownLeft = false;
	bool unknownRight = false;
	int roomMode = 0;
	if (opaque != NULL  &&  strcmp (opaque, "noschema-left") == 0)
		unknownLeft = true;
	else if (opaque != NULL  &&  strcmp (opaque, "noschema-right") == 0)
		unknownRight = true;
	else if (opaque != NULL  &&  strcmp (opaque, "none") != 0)
	{
		char const * spec = opaque;
		if (strncmp (spec, "need-", 5) == 0)
		{
			roomMode = 1;
			spec += 5;
		}
		else if (strncmp (spec, "stuck-", 6) == 0)
		{
			roomMode = 2;
			spec += 6;
		}
		opaqueLeft = strcmp (spec, "left") == 0  ||  strcmp (spec, "both") == 0;
		opaqueRight = strcmp (spec, "right") == 0  ||  strcmp (spec, "both") == 0;
		if ( ! opaqueLeft  &&  ! opaqueRight)
			return fail ("unknown opaque side");
	}
	int const liveBefore = Record::liveCount ();
	int const joinsBefore = MergeJoinIterator::liveCount ();
	int const sortsBefore = SortIterator::liveCount ();
	int const tempsBefore = tempDirs ();
	std::vector<int> const leftKey = parseKeys (leftKeys);
	std::vector<int> const rightKey = parseKeys (rightKeys);
	Plan * left = new ScanPlan (leftPath);
	Plan * right = new ScanPlan (rightPath);
	if (unknownLeft)
	{
		delete left;
		left = new EmptyUnknownPlan ();
	}
	if (unknownRight)
	{
		delete right;
		right = new EmptyUnknownPlan ();
	}
	if (sorted)
	{
		// The sort witness needs the scan witness's input summary.
		if ( ! unknownLeft)
			left = new SortPlan (new WitnessPlan (left), leftKey);
		if ( ! unknownRight)
			right = new SortPlan (new WitnessPlan (right), rightKey);
	}
	if (roomMode != 0)
	{
		bool const stay = roomMode == 2;
		if (opaqueLeft)
			left = new RoomPlan (left, stay);
		if (opaqueRight)
			right = new RoomPlan (right, stay);
	}
	else
	{
		if (opaqueLeft)
			left = new OpaquePlan (left);
		if (opaqueRight)
			right = new OpaquePlan (right);
	}
	if (boomSide == 1)
		left = new BoomPlan (left, boomInit, boomSucceed);
	else if (boomSide == 2)
		right = new BoomPlan (right, boomInit, boomSucceed);
	left = new WitnessPlan (left);
	right = new WitnessPlan (right);
	Plan * produced = new MergeJoinPlan (left, right, leftKey, rightKey, kind);
	if (downstream != 0)
	{
		std::vector<int> const down = parseKeys (downKeys);
		WitnessPlan * const child = new WitnessPlan (produced);
		SortMode const mode = downstream == 2 ? COUNT : PLAIN;
		try
		{
			// On throw, SortPlan's destructor deletes child and the join.
			produced = new SortPlan (child, down, mode, ALL_ROWS);
		}
		catch (PlanError const & error)
		{
			printf ("LIVE before=%d after=%d\n", liveBefore, Record::liveCount ());
			fflush (stdout);
			clearJoinHooks ();
			if (tempDirs () != tempsBefore)
				return fail ("temporary files leaked");
			return fail (error.message ());
		}
	}
	WitnessPlan * const wrapped = new WitnessPlan (produced);
	if (alloc)
		allocStart ();
	Iterator * it = NULL;
	FILE * out = NULL;
	unsigned rows = 0;
	try
	{
		it = wrapped->init ();
		out = fopen (outPath, "w");
		if (out == NULL)
			throw PlanError ("cannot write output");
		int heldPeak = 0;
		while (limit == 0  ||  rows < limit)
		{
			Record * const row = it->next ();
			int const liveNow = Record::liveCount ();
			if (liveNow > heldPeak)
				heldPeak = liveNow;
			if (row == NULL)
				break;
			bool const wrote = row->write (out);
			delete row;
			int const afterRow = Record::liveCount ();
			if (afterRow > heldPeak)
				heldPeak = afterRow;
			if ( ! wrote)
				throw PlanError ("cannot write output");
			++ rows;
		}
		if (limit == 0)
		{
			Record * const extra = it->next ();
			if (extra != NULL)
			{
				delete extra;
				throw PlanError ("join repeated EOF returned a row");
			}
		}
		if (fflush (out) != 0)
			throw PlanError ("cannot write output");
		WitnessIterator * const outer = dynamic_cast <WitnessIterator *> (it);
		MergeJoinIterator * const join = outer == NULL ? NULL
				: dynamic_cast <MergeJoinIterator *> (outer->input ());
		unsigned long long const peak = join == NULL ? 0
				: (unsigned long long) join->accountedPeak ();
		int const spills = join == NULL ? 0 : join->spillFiles ();
		unsigned long long const leftRuns = join == NULL ? 0
				: (unsigned long long) sortRuns (join->leftInput ());
		unsigned long long const rightRuns = join == NULL ? 0
				: (unsigned long long) sortRuns (join->rightInput ());
		unsigned long long const leftIn = join == NULL ? 0
				: (unsigned long long) join->leftReads ();
		unsigned long long const rightIn = join == NULL ? 0
				: (unsigned long long) join->rightReads ();
		int const held = Record::liveCount ();
		int const verified = wrapped->sortVerified () ? 1 : 0;
		delete it;
		it = NULL;
		delete wrapped;
		fclose (out);
		out = NULL;
		int const liveAfter = Record::liveCount ();
		int const temps = tempDirs () - tempsBefore;
		unsigned long long const allocPeak = alloc ? joinAllocPeak () : 0;
		printf ("RESULT rows=%u peak=%llu budget=%llu spills=%d temps=%d "
				"alloc_tracked=%d alloc_peak=%llu verified=%d held=%d live=%d "
				"left_runs=%llu right_runs=%llu left_in=%llu right_in=%llu "
				"held_peak=%d\n",
				rows, peak, (unsigned long long) MEMORY_SIZE, spills, temps,
				alloc ? allocTracked () : 0, allocPeak, verified, held, liveAfter,
				leftRuns, rightRuns, leftIn, rightIn, heldPeak);
		fflush (stdout);
		clearJoinHooks ();
		if (temps != 0)
			return fail ("temporary files leaked");
		return 0;
	}
	catch (PlanError const & error)
	{
		if (boomSide != 0)
			reportChildFailure (kind, boomSide, boomInit, boomSucceed, rows,
					wrapped, it);
		delete it;
		it = NULL;
		delete wrapped;
		if (out != NULL)
			fclose (out);
		clearJoinHooks ();
		if (tempDirs () != tempsBefore)
			return fail ("temporary files leaked");
		printf ("LIVE before=%d after=%d\n", liveBefore, Record::liveCount ());
		if (boomSide != 0)
			printf ("ITERS join_before=%d join_after=%d sort_before=%d sort_after=%d\n",
					joinsBefore, MergeJoinIterator::liveCount (),
					sortsBefore, SortIterator::liveCount ());
		fflush (stdout);
		return fail (error.message ());
	}
	catch (std::bad_alloc const &)
	{
		int spills = 0;
		if (it != NULL)
		{
			WitnessIterator * const outer = dynamic_cast <WitnessIterator *> (it);
			MergeJoinIterator * const join = outer == NULL ? NULL
					: dynamic_cast <MergeJoinIterator *> (outer->input ());
			if (join != NULL)
				spills = join->spillFiles ();
		}
		delete it;
		it = NULL;
		delete wrapped;
		if (out != NULL)
			fclose (out);
		clearJoinHooks ();
		if (outputFail)
		{
			printf ("LIVE before=%d after=%d spills=%d\n",
					liveBefore, Record::liveCount (), spills);
			fflush (stdout);
		}
		if (tempDirs () != tempsBefore)
			return fail ("temporary files leaked");
		return fail ("bad_alloc");
	}
} // joinTsv

int main (int argc, char * argv [])
{
	try
	{
		if (argc < 2)
			return fail ("missing mode");
		if (strcmp (argv [1], "probe") == 0)
			return probe ();
		if (strcmp (argv [1], "roundtrip") == 0)
			return roundTrip ();
		if (strcmp (argv [1], "corrupt") == 0)
			return corrupt ();
		if (strcmp (argv [1], "sort-fixed") == 0  &&  argc == 6)
			return sortFixed (argv [2], argv [3],
					strtoul (argv [4], NULL, 10),
					(unsigned) strtoul (argv [5], NULL, 10), false);
		if (strcmp (argv [1], "witness-fixed") == 0  &&  argc == 6)
			return sortFixed (argv [2], argv [3],
					strtoul (argv [4], NULL, 10),
					(unsigned) strtoul (argv [5], NULL, 10), true);
		if (strcmp (argv [1], "sort-tsv") == 0  &&  argc == 5)
			return sortTsv (argv [2], argv [3], argv [4], TsvSort, false, false);
		if (strcmp (argv [1], "sort-tsv-alloc") == 0  &&  argc == 5)
			return sortTsv (argv [2], argv [3], argv [4], TsvSort, false, true);
		if (strcmp (argv [1], "witness-tsv") == 0  &&  argc == 5)
			return sortTsv (argv [2], argv [3], argv [4], TsvSort, true, false);
		if (strcmp (argv [1], "sort-distinct") == 0  &&  argc == 5)
			return sortTsv (argv [2], argv [3], argv [4], TsvDistinct, true, false);
		if (strcmp (argv [1], "sort-distinct-alloc") == 0  &&  argc == 5)
			return sortTsv (argv [2], argv [3], argv [4], TsvDistinct, false, true);
		if (strcmp (argv [1], "instream-distinct") == 0  &&  argc == 5)
			return sortTsv (argv [2], argv [3], argv [4], TsvInStream, true, false);
		if ((strcmp (argv [1], "sort-count") == 0
				||  strcmp (argv [1], "sort-count-alloc") == 0
				||  strcmp (argv [1], "instream-count") == 0)  &&  argc == 6)
		{
			int counted = ALL_ROWS;
			if (strcmp (argv [5], "*") != 0)
				counted = (int) strtol (argv [5], NULL, 10);
			bool const alloc = strcmp (argv [1], "sort-count-alloc") == 0;
			bool const stream = strcmp (argv [1], "instream-count") == 0;
			TsvQuery const query = stream ? TsvInCount : TsvCount;
			return sortTsv (argv [2], argv [3], argv [4], query, ! alloc, alloc, counted);
		}
		if (strcmp (argv [1], "early") == 0  &&  argc == 5)
			return earlyStop (argv [2], strtoul (argv [3], NULL, 10),
					(unsigned) strtoul (argv [4], NULL, 10));
		if (strcmp (argv [1], "repeat") == 0  &&  argc == 5)
			return repeatAndInterleave (argv [2], strtoul (argv [3], NULL, 10),
					(unsigned) strtoul (argv [4], NULL, 10));
		if (strcmp (argv [1], "write-fail") == 0  &&  argc == 5)
			return writeFail (argv [2], strtoul (argv [3], NULL, 10),
					(unsigned) strtoul (argv [4], NULL, 10));
		if ((strcmp (argv [1], "join-tsv") == 0
				|| strcmp (argv [1], "join-tsv-alloc") == 0)
				&&  (argc == 9  ||  argc == 10  ||  argc == 11))
		{
			unsigned limit = 0;
			if (strcmp (argv [8], "all") != 0)
				limit = (unsigned) strtoul (argv [8], NULL, 10);
			char const * const opaque = argc >= 10 ? argv [9] : NULL;
			JoinType const kind = argc == 11 ? parseJoinType (argv [10]) : INNER;
			return joinTsv (argv [2], argv [3], argv [4], argv [5], argv [6],
					strcmp (argv [7], "sort") == 0,
					strcmp (argv [1], "join-tsv-alloc") == 0,
					limit, 0, 0, false, false,
					opaque, kind, 0, false);
		}
		if (strcmp (argv [1], "join-fault") == 0  &&  (argc == 8  ||  argc == 9))
		{
			int fault = 0;
			if (strcmp (argv [7], "drop") == 0)
				fault = 1;
			else if (strcmp (argv [7], "dup") == 0)
				fault = 2;
			else if (strcmp (argv [7], "mutate") == 0)
				fault = 3;
			else if (strcmp (argv [7], "null") == 0)
				fault = 4;
			else if (strcmp (argv [7], "first") == 0)
				fault = 5;
			else if (strcmp (argv [7], "cross") == 0)
				fault = 6;
			else if (strcmp (argv [7], "skip") == 0)
				fault = 7;
			else if (strcmp (argv [7], "dropload") == 0)
				fault = 8;
			else if (strcmp (argv [7], "preskip") == 0)
				fault = 9;
			else if (strcmp (argv [7], "dropunmatch") == 0)
				fault = 10;
			else if (strcmp (argv [7], "dupunmatch") == 0)
				fault = 11;
			else if (strcmp (argv [7], "badpad") == 0)
				fault = 12;
			else if (strcmp (argv [7], "swap") == 0)
				fault = 13;
			else if (strcmp (argv [7], "droptail") == 0)
				fault = 14;
			else if (strcmp (argv [7], "shortpad") == 0)
				fault = 15;
			else if (strcmp (argv [7], "amplify") == 0)
				fault = 16;
			else if (strcmp (argv [7], "once") == 0)
				fault = 17;
			else if (strcmp (argv [7], "invert") == 0)
				fault = 18;
			else if (strcmp (argv [7], "wrongside") == 0)
				fault = 19;
			else
				return fail ("unknown join fault");
			JoinType const kind = argc == 9 ? parseJoinType (argv [8]) : INNER;
			return joinTsv (argv [2], argv [3], argv [4], argv [5], argv [6],
					false, false, 0, fault, 0, false, false, NULL, kind, 0, false);
		}
		if (strcmp (argv [1], "join-io") == 0  &&  (argc == 8  ||  argc == 9))
		{
			int io = 0;
			bool dirFail = false;
			if (strcmp (argv [7], "write") == 0)
				io = 1;
			else if (strcmp (argv [7], "read") == 0)
				io = 2;
			else if (strcmp (argv [7], "dir") == 0)
				dirFail = true;
			else
				return fail ("unknown join io fault");
			JoinType const kind = argc == 9 ? parseJoinType (argv [8]) : INNER;
			return joinTsv (argv [2], argv [3], argv [4], argv [5], argv [6],
					false, false, 0, 0, io, dirFail, false, NULL, kind, 0, false);
		}
		if (strcmp (argv [1], "join-output-fail") == 0
				&&  (argc == 7  ||  argc == 8  ||  argc == 9))
		{
			JoinType const kind = argc >= 8 ? parseJoinType (argv [7]) : INNER;
			g_outputSkip = argc == 9 ? atoi (argv [8]) : 0;
			return joinTsv (argv [2], argv [3], argv [4], argv [5], argv [6],
					false, false, 0, 0, 0, false, true, NULL, kind, 0, false);
		}
		if (strcmp (argv [1], "join-downstream") == 0  &&  argc == 10)
		{
			int downstream = 0;
			if (strcmp (argv [8], "sort") == 0)
				downstream = 1;
			else if (strcmp (argv [8], "count") == 0)
				downstream = 2;
			else
				return fail ("unknown downstream");
			return joinTsv (argv [2], argv [3], argv [4], argv [5], argv [6],
					false, true, 0, 0, 0, false, false, NULL,
					parseJoinType (argv [7]), 0, false, downstream, argv [9]);
		}
		if (strcmp (argv [1], "join-child-fail") == 0
				&&  (argc == 9  ||  argc == 10))
		{
			int side = 0;
			if (strcmp (argv [7], "left") == 0)
				side = 1;
			else if (strcmp (argv [7], "right") == 0)
				side = 2;
			else
				return fail ("unknown child side");
			bool atInit = false;
			int succeed = 0;
			if (strcmp (argv [8], "init") == 0)
				atInit = true;
			else if (strcmp (argv [8], "next") == 0)
				succeed = 0;
			else if (strcmp (argv [8], "next-after") == 0)
				succeed = 1;
			else
				return fail ("unknown child point");
			// argc 9 keeps the previous FULL_OUTER default.
			JoinType const kind = argc == 10 ? parseJoinType (argv [9]) : FULL_OUTER;
			return joinTsv (argv [2], argv [3], argv [4], argv [5], argv [6],
					false, false, 0, 0, 0, false, false, NULL, kind,
					side, atInit, 0, NULL, succeed);
		}
		if (strcmp (argv [1], "oversize") == 0  &&  argc == 3)
		{
			int const liveBefore = Record::liveCount ();
			int const tempsBefore = tempDirs ();
			Plan * plan = NULL;
			Iterator * it = NULL;
			try
			{
				unsigned const size = (unsigned) strtoul (argv [2], NULL, 10);
				plan = new SortPlan (new ScanPlan (1, (RowSize) size, NULL));
				it = plan->init ();
				delete it;
				delete plan;
				return fail ("oversized record was accepted");
			}
			catch (PlanError const & error)
			{
				delete it;
				delete plan;
				if (Record::liveCount () != liveBefore  ||  tempDirs () != tempsBefore)
					return fail ("cleanup failed");
				return fail (error.message ());
			}
		}
		return fail ("unknown mode");
	}
	catch (PlanError const & error)
	{
		return fail (error.message ());
	}
} // main
