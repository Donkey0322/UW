#include <dirent.h>
#include <signal.h>
#include <unistd.h>
#include <new>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>

#include <algorithm>
#include <string>
#include <vector>

#include <MemHierarchy.h>
#include "Record.h"
#include "RunStore.h"
#include "InStream.h"
#include "Filter.h"
#include "MergeJoin.h"
#include "HashJoin.h"
#include "Scan.h"
#include "Sort.h"
#include "StorageTierOptions.h"
#include "Witness.h"

extern "C" int cs764_filter_fault;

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

// columnCount stays unknown. next() still returns the child's rows, so a set
// learns the shared width from the first real row.
class HiddenSchemaPlan : public Plan
{
public:
	explicit HiddenSchemaPlan (Plan * const input) : _input (input) {}
	~HiddenSchemaPlan () { delete _input; }
	Iterator * init () const;
	int columnCount () const { return -1; }
private:
	Plan * const _input;
};

Iterator * HiddenSchemaPlan::init () const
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
} // HiddenSchemaPlan::init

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
	void * owner;
};

struct OwnerAccount
{
	void * owner;
	size_t live;
	size_t peak;
};

static AllocSlot * g_slots = NULL;
static size_t g_slotCount = 0;
static size_t g_slotCap = 0;
static size_t g_sortLive = 0;
static size_t g_sortPeak = 0;
static size_t g_joinLive = 0;
static size_t g_joinPeak = 0;
static void * g_sortOwner = NULL;
static void * g_ownerStack [16];
static int g_ownerTop = 0;
static OwnerAccount g_owners [16];
static int g_phase = 0;
static bool g_tracking = false;
static int g_newSerial = 0;
static int g_newFailAt = 0;
static int g_outstanding = 0;

extern "C" void (* cs764_alloc_phase_hook) (int);
extern "C" void (* cs764_transfer_owned) (void *);
extern "C" void (* cs764_push_sort_owner) (void *);
extern "C" void (* cs764_pop_sort_owner) ();
extern "C" void (* cs764_adopt_record) (Record *);

static OwnerAccount * ownerAccount (void * const owner, bool const create)
{
	if (owner == NULL)
		return NULL;
	for (int i = 0;  i < 16;  ++ i)
	{
		if (g_owners [i].owner == owner)
			return & g_owners [i];
	}
	if ( ! create)
		return NULL;
	for (int i = 0;  i < 16;  ++ i)
	{
		if (g_owners [i].owner == NULL)
		{
			g_owners [i].owner = owner;
			g_owners [i].live = 0;
			g_owners [i].peak = 0;
			return & g_owners [i];
		}
	}
	return NULL;
} // ownerAccount

static void ownerAdd (void * const owner, size_t const bytes)
{
	OwnerAccount * const account = ownerAccount (owner, true);
	if (account == NULL)
		return;
	account->live += bytes;
	if (account->live > account->peak)
		account->peak = account->live;
} // ownerAdd

static void ownerSub (void * const owner, size_t const bytes)
{
	OwnerAccount * const account = ownerAccount (owner, false);
	if (account == NULL)
		return;
	if (account->live >= bytes)
		account->live -= bytes;
	else
		account->live = 0;
} // ownerSub

extern "C" void cs764_driver_push_owner (void * const owner)
{
	if (g_ownerTop < 16)
		g_ownerStack [g_ownerTop ++] = g_sortOwner;
	g_sortOwner = owner;
} // cs764_driver_push_owner

extern "C" void cs764_driver_pop_owner ()
{
	if (g_ownerTop <= 0)
	{
		g_sortOwner = NULL;
		return;
	}
	g_sortOwner = g_ownerStack [-- g_ownerTop];
} // cs764_driver_pop_owner

static void adoptVisit (void * const pointer, void * const)
{
	if ( ! g_tracking  ||  pointer == NULL)
		return;
	for (size_t i = 0;  i < g_slotCount;  ++ i)
	{
		if (g_slots [i].pointer != pointer)
			continue;
		if (g_slots [i].phase == 0)
		{
			if (g_slots [i].owner != g_sortOwner)
			{
				ownerSub (g_slots [i].owner, g_slots [i].bytes);
				g_slots [i].owner = g_sortOwner;
				ownerAdd (g_sortOwner, g_slots [i].bytes);
			}
			return;
		}
		if (g_slots [i].phase == 6)
			g_joinLive -= g_slots [i].bytes;
		g_slots [i].phase = 0;
		g_slots [i].owner = g_sortOwner;
		g_sortLive += g_slots [i].bytes;
		if (g_sortLive > g_sortPeak)
			g_sortPeak = g_sortLive;
		ownerAdd (g_sortOwner, g_slots [i].bytes);
		return;
	}
} // adoptVisit

extern "C" void cs764_driver_adopt_record (Record * const row)
{
	if ( ! g_tracking  ||  row == NULL)
		return;
	row->visitAllocations (adoptVisit, NULL);
} // cs764_driver_adopt_record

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
		// Phase 0 is one sort instance. Every other phase was not counted
		// there: phase 7 is scratch inside a child of the join, freed before
		// return or moved here with the record the join now holds.
		if (g_slots [i].phase == 0)
		{
			g_sortLive -= g_slots [i].bytes;
			ownerSub (g_slots [i].owner, g_slots [i].bytes);
		}
		g_slots [i].owner = NULL;
		g_slots [i].phase = 6;
		g_joinLive += g_slots [i].bytes;
		if (g_joinLive > g_joinPeak)
			g_joinPeak = g_joinLive;
		return;
	}
} // transferOwned

extern "C" void (*cs764_hash_handoff)(Record *);
static void hashDetachVisit(void *pointer, void *)
{
    if(!g_tracking) return;
    for(size_t i=0;i<g_slotCount;++i) if(g_slots[i].pointer==pointer) {
        if(g_slots[i].phase==0) {
            g_sortLive-=g_slots[i].bytes;
            ownerSub(g_slots[i].owner,g_slots[i].bytes);
        } else if(g_slots[i].phase==6) g_joinLive-=g_slots[i].bytes;
        g_slots[i].phase=7; g_slots[i].owner=NULL;
        return;
    }
}
static void hashDetach(Record *row) { row->visitAllocations(hashDetachVisit,NULL); }

static void adoptChildAllocations ()
{
	for (size_t i = 0;  i < g_slotCount;  ++ i)
	{
		if (g_slots [i].phase != 1)
			continue;
		g_slots [i].phase = 0;
		g_slots [i].owner = g_sortOwner;
		g_sortLive += g_slots [i].bytes;
		ownerAdd (g_sortOwner, g_slots [i].bytes);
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
	g_slots [g_slotCount].owner = (g_phase == 0) ? g_sortOwner : NULL;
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
	ownerAdd (g_sortOwner, bytes);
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
		{
			g_sortLive -= g_slots [i].bytes;
			ownerSub (g_slots [i].owner, g_slots [i].bytes);
		}
		else if (g_slots [i].phase == 6)
			g_joinLive -= g_slots [i].bytes;
		g_slots [i] = g_slots [g_slotCount - 1];
		-- g_slotCount;
		return;
	}
} // trackRemove

void * operator new (std::size_t bytes)
{
    if (cs764_read_ahead_worker) abort (); // worker must never touch the registry
	if (g_newFailAt > 0)
	{
		++ g_newSerial;
		if (g_newSerial == g_newFailAt)
			throw std::bad_alloc ();
	}
	if (bytes == 0)
		bytes = 1;
	void * const pointer = malloc (bytes);
	if (pointer == NULL)
		throw std::bad_alloc ();
	++ g_outstanding;
	trackAdd (pointer, bytes);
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
	g_sortOwner = NULL;
	g_ownerTop = 0;
	for (int i = 0;  i < 16;  ++ i)
	{
		g_owners [i].owner = NULL;
		g_owners [i].live = 0;
		g_owners [i].peak = 0;
		g_ownerStack [i] = NULL;
	}
	cs764_alloc_phase_hook = cs764_note_alloc_phase;
	cs764_transfer_owned = transferOwned;
	cs764_push_sort_owner = cs764_driver_push_owner;
	cs764_pop_sort_owner = cs764_driver_pop_owner;
	cs764_adopt_record = cs764_driver_adopt_record;
	cs764_hash_handoff = hashDetach;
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
	cs764_push_sort_owner = NULL;
	cs764_pop_sort_owner = NULL;
	cs764_adopt_record = NULL;
	cs764_hash_handoff = NULL;
	return peak;
} // allocWorkingPeak

static unsigned long long joinAllocPeak ()
{
	return (unsigned long long) g_joinPeak;
} // joinAllocPeak

static unsigned long long joinAllocLive ()
{
	return (unsigned long long) g_joinLive;
} // joinAllocLive

static unsigned long long sortOwnerPeak (void * const owner)
{
	OwnerAccount * const account = ownerAccount (owner, false);
	if (account == NULL)
		return 0;
	return (unsigned long long) account->peak;
} // sortOwnerPeak

static unsigned long long otherOwnerLive (void * const owner)
{
	unsigned long long sum = 0;
	for (int i = 0;  i < 16;  ++ i)
	{
		if (g_owners [i].owner == NULL  ||  g_owners [i].owner == owner)
			continue;
		sum += (unsigned long long) g_owners [i].live;
	}
	return sum;
} // otherOwnerLive

static void armNewFail (int const at)
{
	g_newSerial = 0;
	g_newFailAt = at;
} // armNewFail

static void disarmNewFail ()
{
	g_newFailAt = 0;
} // disarmNewFail

static int newFailAvailable ()
{
	return 1;
} // newFailAvailable

static int outstandingNew ()
{
	return g_outstanding;
} // outstandingNew
#else
static void armNewFail (int const) {}
static void disarmNewFail () {}
static int newFailAvailable () { return 0; }
static int outstandingNew () { return -1; }
static void allocStart () {}
static int allocTracked () { return 0; }
static unsigned long long allocWorkingPeak () { return 0; }
static unsigned long long joinAllocPeak () { return 0; }
static unsigned long long joinAllocLive () { return 0; }
static unsigned long long sortOwnerPeak (void * const) { return 0; }
static unsigned long long otherOwnerLive (void * const) { return 0; }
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

static SortPlan * adaptPlan (SortPlan * const plan, bool const adaptive,
		bool const cacheRuns = true, bool const readAhead = false, bool const ovc = false, bool const control = false, StorageTierOptions const *tierOptions=NULL)
{
	plan->setAdaptiveEnabled (adaptive);
	plan->setCacheRunsEnabled (cacheRuns);
    plan->setReadAheadEnabled (readAhead);
    plan->setOffsetValueCodingEnabled(ovc);
    plan->setOffsetValueCodingFullScanControl(control);
    if(tierOptions) { try { tierOptions->apply(plan); } catch(...) { delete plan; throw; } }
	return plan;
} // adaptPlan

// Optional trailing tokens after the existing command argc: adaptive=on|off
// and cache-runs=on|off, in any order. Each key may appear at most once.
// Commands without tokens keep both defaults on. Rejects argc < base so
// callers never read argv slots that were not supplied.
static bool commandSortOptions (int const argc, char * argv [], int const base,
		bool & adaptive, bool & cacheRuns, bool & readAhead, bool & ovc, bool & control, StorageTierOptions &tiers)
{
	adaptive = true;
	cacheRuns = true;
    readAhead = false;
    ovc=control=false;
	if (argc < base)
		return false;
	bool seenAdaptive = false;
	bool seenCache = false;
    bool seenReadAhead = false;
    bool seenOvc=false, seenControl=false;
	for (int i = base;  i < argc;  ++ i)
	{
		if (strcmp (argv [i], "adaptive=on") == 0)
		{
			if (seenAdaptive)
				return false;
			seenAdaptive = true;
			adaptive = true;
		}
		else if (strcmp (argv [i], "adaptive=off") == 0)
		{
			if (seenAdaptive)
				return false;
			seenAdaptive = true;
			adaptive = false;
		}
		else if (strcmp (argv [i], "cache-runs=on") == 0)
		{
			if (seenCache)
				return false;
			seenCache = true;
			cacheRuns = true;
		}
		else if (strcmp (argv [i], "cache-runs=off") == 0)
		{
			if (seenCache)
				return false;
			seenCache = true;
			cacheRuns = false;
		}
        else if (strcmp (argv[i], "read-ahead=on") == 0 ||
                 strcmp (argv[i], "read-ahead=off") == 0)
        {
            if (seenReadAhead) return false;
            seenReadAhead = true;
            readAhead = strcmp (argv[i], "read-ahead=on") == 0;
        }
        else if (strcmp(argv[i],"ovc=on")==0 || strcmp(argv[i],"ovc=off")==0)
        { if (seenOvc) return false; seenOvc=true; ovc=strcmp(argv[i],"ovc=on")==0; }
        else if (strcmp(argv[i],"ovc-control=on")==0 || strcmp(argv[i],"ovc-control=off")==0)
        { if (seenControl) return false; seenControl=true; control=strcmp(argv[i],"ovc-control=on")==0; }
        else { int result=tiers.token(argv[i]); if(result!=1) return false; }
	}
	return true;
} // commandSortOptions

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
		unsigned long const count, unsigned const size, bool const witness,
		bool const adaptive = true, bool const cacheRuns = true, bool const readAhead = false, bool const ovc = false, bool const control = false, StorageTierOptions const *tierOptions=NULL)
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
			plan = new WitnessPlan (adaptPlan (new SortPlan (new WitnessPlan (scan)),
					adaptive, cacheRuns, readAhead, ovc, control, tierOptions));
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

		plan = adaptPlan (new SortPlan (scan), adaptive, cacheRuns, readAhead, ovc, control, tierOptions);
		allocStart ();
		Record::resetCompareKeyCalls ();
		it = plan->init ();
		SortIterator * const sort = dynamic_cast <SortIterator *> (it);
		if (sort == NULL)
			throw PlanError ("sort iterator missing");
		drainFixed (* it, output);
		unsigned long long runs = sort->initialRunCount ();
		unsigned long long rounds = sort->mergeRoundCount ();
		unsigned long long fan = sort->fanIn ();
		unsigned long long fanLimit = sort->fanInLimit ();
		unsigned long long interFan = sort->intermediateFanIn ();
		unsigned long long wrote = sort->tempBytesWritten ();
		unsigned long long read = sort->tempBytesRead ();
		unsigned long long peak = sort->peakAccountedBytes ();
		unsigned long long budget = sort->memoryBudget ();
		unsigned long long runCmp = sort->runGenerationComparisons ();
		unsigned long long mergeCmp = sort->mergeComparisons ();
		unsigned long long inCount = sort->inputCount ();
		unsigned long long outCount = sort->outputCount ();
		unsigned long long residentRows = sort->residentRows ();
		unsigned long long residentBytes = sort->residentBytes ();
		unsigned long long diskRows = sort->initialDiskRows ();
		unsigned long long diskBytes = sort->initialDiskBytes ();
		unsigned long long interOutRows = sort->intermediateOutRows ();
		unsigned long long interOutBytes = sort->intermediateOutBytes ();
		unsigned long long finalRead = sort->finalReadBytes ();
		unsigned long long serialized = sort->serializedRunBytes ();
		unsigned long long spillChoice = sort->choiceSpillRows ();
		unsigned long long keepChoice = sort->choiceKeepRows ();
		unsigned long long verifyComps = sort->cacheVerifyComparisons ();
		unsigned long long keyCompares = Record::compareKeyCallCount ();
        unsigned long long ovcCompares=sort->offsetValueComparisons();
		int const tracked = allocTracked ();
		unsigned long long const allocPeak = allocWorkingPeak ();
		delete it;
		it = NULL;
		delete plan;
		plan = NULL;
		if (Record::liveCount () != liveBefore  ||  tempDirs () != tempsBefore)
			return fail ("cleanup failed");
		printf ("RESULT runs=%llu rounds=%llu fan_in=%llu fan_in_limit=%llu "
				"intermediate_fan_in=%llu "
				"write_bytes=%llu read_bytes=%llu peak=%llu budget=%llu "
				"run_comparisons=%llu merge_comparisons=%llu input=%llu output=%llu "
				"verified=0 temps=%d alloc_tracked=%d alloc_peak=%llu "
				"resident_rows=%llu resident_bytes=%llu initial_disk_rows=%llu "
				"initial_disk_bytes=%llu intermediate_out_rows=%llu "
				"intermediate_out_bytes=%llu final_read_bytes=%llu "
				"serialized_bytes=%llu spill_choice_rows=%llu keep_rewrite_rows=%llu "
				"key_compares=%llu cache_verify_comparisons=%llu ovc_comparisons=%llu\n",
				runs, rounds, fan, fanLimit, interFan,
				wrote, read, peak, budget,
				runCmp, mergeCmp, inCount, outCount, tempDirs (),
				tracked, allocPeak, residentRows, residentBytes, diskRows,
				diskBytes, interOutRows, interOutBytes, finalRead,
				serialized, spillChoice, keepChoice, keyCompares, verifyComps, ovcCompares);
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
		bool const witness, bool const measure, int const counted = ALL_ROWS,
		bool const adaptive = true, bool const cacheRuns = true, bool const readAhead = false, bool const ovc = false, bool const control = false, StorageTierOptions const *tierOptions=NULL)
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
			Plan * const sorted = new WitnessPlan (adaptPlan (new SortPlan (
					new WitnessPlan (scan), keys), adaptive, cacheRuns, readAhead, ovc, control, tierOptions));
			Plan * const stream = new InStreamPlan (sorted, keys, DISTINCT);
			plan = witness ? new WitnessPlan (stream) : stream;
		}
		else if (query == TsvInCount)
		{
			Plan * const sorted = new WitnessPlan (adaptPlan (new SortPlan (
					new WitnessPlan (scan), keys), adaptive, cacheRuns, readAhead, ovc, control, tierOptions));
			Plan * const stream = new InStreamPlan (sorted, keys, COUNT, counted);
			plan = witness ? new WitnessPlan (stream) : stream;
		}
		else if (query == TsvCount)
		{
			if (witness)
				plan = new WitnessPlan (adaptPlan (new SortPlan (new WitnessPlan (scan), keys, COUNT, counted), adaptive, cacheRuns, readAhead, ovc, control, tierOptions));
			else if (measure)
				plan = adaptPlan (new SortPlan (scan, keys, COUNT, counted), adaptive, cacheRuns, readAhead, ovc, control, tierOptions);
			else
				plan = adaptPlan (new SortPlan (new WitnessPlan (scan), keys, COUNT, counted), adaptive, cacheRuns, readAhead, ovc, control, tierOptions);
		}
		else if (query == TsvDistinct)
		{
			if (witness)
				plan = new WitnessPlan (adaptPlan (new SortPlan (new WitnessPlan (scan), keys, DISTINCT), adaptive, cacheRuns, readAhead, ovc, control, tierOptions));
			else if (measure)
				plan = adaptPlan (new SortPlan (scan, keys, DISTINCT), adaptive, cacheRuns, readAhead, ovc, control, tierOptions);
			else
				plan = adaptPlan (new SortPlan (new WitnessPlan (scan), keys, DISTINCT), adaptive, cacheRuns, readAhead, ovc, control, tierOptions);
		}
		else if (witness)
			plan = new WitnessPlan (adaptPlan (new SortPlan (new WitnessPlan (scan), keys), adaptive, cacheRuns, readAhead, ovc, control, tierOptions));
		else if (measure)
			plan = adaptPlan (new SortPlan (scan, keys), adaptive, cacheRuns, readAhead, ovc, control, tierOptions);
		else
			plan = adaptPlan (new SortPlan (new WitnessPlan (scan), keys), adaptive, cacheRuns, readAhead, ovc, control, tierOptions);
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
		unsigned long long runs = 0, rounds = 0, fan = 0, fanLimit = 0, interFan = 0;
		unsigned long long wrote = 0, read = 0, peak = 0, budget = 0;
		unsigned long long runCmp = 0, mergeCmp = 0, inCount = 0, outCount = 0;
		unsigned long long loadCalls = 0;
		unsigned long long residentRows = 0, residentBytes = 0;
		unsigned long long diskRows = 0, diskBytes = 0;
		unsigned long long interOutRows = 0, interOutBytes = 0, finalRead = 0;
		if (sort != NULL)
		{
			loadCalls = sort->loadAccountedCalls ();
			runs = sort->initialRunCount ();
			rounds = sort->mergeRoundCount ();
			fan = sort->fanIn ();
			fanLimit = sort->fanInLimit ();
			interFan = sort->intermediateFanIn ();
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
			residentRows = sort->residentRows ();
			residentBytes = sort->residentBytes ();
			diskRows = sort->initialDiskRows ();
			diskBytes = sort->initialDiskBytes ();
			interOutRows = sort->intermediateOutRows ();
			interOutBytes = sort->intermediateOutBytes ();
			finalRead = sort->finalReadBytes ();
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
					"intermediate_fan_in=%llu "
					"write_bytes=%llu read_bytes=%llu peak=%llu budget=%llu "
					"run_comparisons=%llu merge_comparisons=%llu input=%llu output=%llu "
					"verified=%d temps=%d alloc_tracked=%d alloc_peak=%llu load_calls=%llu "
					"resident_rows=%llu resident_bytes=%llu initial_disk_rows=%llu "
					"initial_disk_bytes=%llu intermediate_out_rows=%llu "
					"intermediate_out_bytes=%llu final_read_bytes=%llu\n",
					runs, rounds, fan, fanLimit, interFan,
					wrote, read, peak, budget,
					runCmp, mergeCmp, inCount, outCount, verified, tempDirs (),
					tracked, allocPeak, loadCalls, residentRows, residentBytes,
					diskRows, diskBytes, interOutRows, interOutBytes, finalRead);
		else if (sort != NULL)
			printf ("RESULT runs=%llu rounds=%llu fan_in=%llu fan_in_limit=%llu "
					"write_bytes=%llu read_bytes=%llu peak=%llu budget=%llu "
					"run_comparisons=%llu merge_comparisons=%llu input=%llu output=%llu "
					"verified=%d temps=%d load_calls=%llu "
					"resident_rows=%llu initial_disk_rows=%llu "
					"intermediate_out_rows=%llu intermediate_out_bytes=%llu "
					"final_read_bytes=%llu\n",
					runs, rounds, fan, fanLimit, wrote, read, peak, budget,
					runCmp, mergeCmp, inCount, outCount, verified, tempDirs (),
					loadCalls, residentRows, diskRows, interOutRows,
					interOutBytes, finalRead);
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

static char const * setTypeName (int const op)
{
	if (op == (int) INTERSECT)
		return "intersect";
	if (op == (int) UNION)
		return "union";
	if (op == (int) DIFFERENCE)
		return "difference";
	return "unknown";
} // setTypeName

static int parseSet (char const * const text)
{
	if (text == NULL)
		return -1;
	if (strcmp (text, "intersect") == 0)
		return (int) INTERSECT;
	if (strcmp (text, "union") == 0)
		return (int) UNION;
	if (strcmp (text, "difference") == 0)
		return (int) DIFFERENCE;
	return -1;
} // parseSet

static char const * childPointName (bool const atInit, int const succeed)
{
	if (atInit)
		return "init";
	if (succeed <= 0)
		return "next";
	return "next-after";
} // childPointName

// Printed before the iterator is deleted. A second next() must keep failing.
static void reportChildFailure (char const * const kind, int const boomSide,
		bool const boomInit, int const boomSucceed, unsigned const rows,
		WitnessPlan * const wrapped, Iterator * const it)
{
	char const * const side = boomSide == 1 ? "left" : "right";
	printf ("CHILD kind=%s side=%s point=%s rows=%u\n",
			kind, side,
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
		char const * const downKeys = NULL, int const boomSucceed = 0,
		int const setOp = -1)
{
	cs764_join_fault = fault;
	cs764_join_io_fault = ioFault;
	cs764_before_join_dir_assign = dirFail ? joinDirAssignThrows : NULL;
	cs764_before_join_output = outputFail ? joinOutputThrows : NULL;
	bool opaqueLeft = false;
	bool opaqueRight = false;
	bool unknownLeft = false;
	bool unknownRight = false;
	bool hiddenLeft = false;
	bool hiddenRight = false;
	int roomMode = 0;
	if (opaque != NULL  &&  strcmp (opaque, "hidden-left") == 0)
		hiddenLeft = true;
	else if (opaque != NULL  &&  strcmp (opaque, "hidden-right") == 0)
		hiddenRight = true;
	else if (opaque != NULL  &&  strcmp (opaque, "hidden-both") == 0)
	{
		hiddenLeft = true;
		hiddenRight = true;
	}
	else if (opaque != NULL  &&  strcmp (opaque, "noschema-left") == 0)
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
	if (hiddenLeft)
		left = new HiddenSchemaPlan (left);
	if (hiddenRight)
		right = new HiddenSchemaPlan (right);
	if (boomSide == 1)
		left = new BoomPlan (left, boomInit, boomSucceed);
	else if (boomSide == 2)
		right = new BoomPlan (right, boomInit, boomSucceed);
	left = new WitnessPlan (left);
	right = new WitnessPlan (right);
	Plan * produced = NULL;
	try
	{
		if (setOp >= 0)
			produced = new MergeJoinPlan (left, right, (SetType) setOp);
		else
			produced = new MergeJoinPlan (left, right, leftKey, rightKey, kind);
	}
	catch (PlanError const & error)
	{
		// The set constructor already deleted both children. A join
		// constructor does not, and this path is not used for joins.
		printf ("LIVE before=%d after=%d\n", liveBefore, Record::liveCount ());
		fflush (stdout);
		clearJoinHooks ();
		if (tempDirs () != tempsBefore)
			return fail ("temporary files leaked");
		return fail (error.message ());
	}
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
			reportChildFailure (setOp >= 0 ? setTypeName (setOp) : joinTypeName (kind),
					boomSide, boomInit, boomSucceed, rows, wrapped, it);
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
		if (outputFail  ||  setOp >= 0)
		{
			if (setOp >= 0)
				printf ("OUTPUT kind=%s rows=%u\n", setTypeName (setOp), rows);
			printf ("LIVE before=%d after=%d spills=%d\n",
					liveBefore, Record::liveCount (), spills);
			fflush (stdout);
		}
		if (tempDirs () != tempsBefore)
			return fail ("temporary files leaked");
		return fail ("bad_alloc");
	}
} // joinTsv

static int setAllocScan (char const * const leftPath, char const * const rightPath,
		int const op)
{
	int const recordsBefore = Record::liveCount ();
	int const joinsBefore = MergeJoinIterator::liveCount ();
	int const tempsBefore = tempDirs ();
	Plan * wrapped = NULL;
	try
	{
		Plan * const left = new WitnessPlan (new ScanPlan (leftPath));
		Plan * const right = new WitnessPlan (new ScanPlan (rightPath));
		wrapped = new WitnessPlan (new MergeJoinPlan (left, right, (SetType) op));
	}
	catch (PlanError const & error)
	{
		return fail (error.message ());
	}
	if ( ! newFailAvailable ())
	{
		Iterator * it = NULL;
		try
		{
			it = wrapped->init ();
			for (Record * row = it->next ();  row != NULL;  row = it->next ())
				delete row;
		}
		catch (...)
		{
			delete it;
			delete wrapped;
			return fail ("set alloc scan threw");
		}
		delete it;
		delete wrapped;
		if (Record::liveCount () != recordsBefore
				||  MergeJoinIterator::liveCount () != joinsBefore
				||  tempDirs () != tempsBefore)
			return fail ("alloc scan leaked");
		printf ("ALLOCSCAN tracked=0 failures=0 cleaned=1\n");
		fflush (stdout);
		return 0;
	}
	for (int n = 1;  n < 4000;  ++ n)
	{
		int const liveNow = Record::liveCount ();
		int const joinsNow = MergeJoinIterator::liveCount ();
		int const tempsNow = tempDirs ();
		armNewFail (n);
		Iterator * it = NULL;
		bool finished = false;
		try
		{
			it = wrapped->init ();
			for (;;)
			{
				Record * const row = it->next ();
				if (row == NULL)
				{
					finished = true;
					break;
				}
				delete row;
			}
		}
		catch (std::bad_alloc const &)
		{
		}
		catch (PlanError const &)
		{
		}
		disarmNewFail ();
		delete it;
		it = NULL;
		if (Record::liveCount () != liveNow
				||  MergeJoinIterator::liveCount () != joinsNow
				||  tempDirs () != tempsNow)
		{
			delete wrapped;
			printf ("ALLOCSCAN tracked=1 failures=%d cleaned=0 at=%d\n", n - 1, n);
			fflush (stdout);
			return fail ("alloc scan leaked");
		}
		if (finished)
		{
			delete wrapped;
			if (Record::liveCount () != recordsBefore
					||  MergeJoinIterator::liveCount () != joinsBefore
					||  tempDirs () != tempsBefore)
				return fail ("alloc scan leaked");
			printf ("ALLOCSCAN tracked=1 failures=%d cleaned=1\n", n - 1);
			fflush (stdout);
			return 0;
		}
	}
	delete wrapped;
	return fail ("alloc scan did not finish");
} // setAllocScan

static int setExercise (char const * const leftPath, char const * const rightPath,
		int const op)
{
	int const recordsBefore = Record::liveCount ();
	int const joinsBefore = MergeJoinIterator::liveCount ();
	int const tempsBefore = tempDirs ();
	WitnessPlan * plan = NULL;
	try
	{
		Plan * const left = new WitnessPlan (new ScanPlan (leftPath));
		Plan * const right = new WitnessPlan (new ScanPlan (rightPath));
		plan = new WitnessPlan (new MergeJoinPlan (left, right, (SetType) op));
	}
	catch (PlanError const & error)
	{
		return fail (error.message ());
	}
	bool rerun = false;
	bool interleave = false;
	bool eof = false;
	try
	{
		Iterator * const first = plan->init ();
		int rows = 0;
		for (Record * row = first->next ();  row != NULL;  row = first->next ())
		{
			delete row;
			++ rows;
		}
		Record * const extra = first->next ();
		eof = extra == NULL;
		delete extra;
		bool const verified1 = plan->sortVerified ();
		delete first;
		Iterator * const second = plan->init ();
		int rows2 = 0;
		for (Record * row = second->next ();  row != NULL;  row = second->next ())
		{
			delete row;
			++ rows2;
		}
		bool const verified2 = plan->sortVerified ();
		delete second;
		rerun = verified1  &&  verified2  &&  rows == rows2;
		Iterator * const leftIt = plan->init ();
		Iterator * const rightIt = plan->init ();
		int gotLeft = 0;
		int gotRight = 0;
		bool broke = false;
		for (;;)
		{
			Record * const a = leftIt->next ();
			Record * const b = rightIt->next ();
			if ((a == NULL) != (b == NULL))
				broke = true;
			if (a == NULL  &&  b == NULL)
				break;
			if (a != NULL  &&  b != NULL  &&  a->compare (* b) != 0)
				broke = true;
			if (a != NULL)
				++ gotLeft;
			if (b != NULL)
				++ gotRight;
			delete a;
			delete b;
		}
		Record * const endLeft = leftIt->next ();
		Record * const endRight = rightIt->next ();
		if (endLeft != NULL  ||  endRight != NULL)
			broke = true;
		delete endLeft;
		delete endRight;
		delete leftIt;
		delete rightIt;
		Iterator * const early = plan->init ();
		Iterator * const other = plan->init ();
		Record * const one = early->next ();
		bool const had = one != NULL;
		delete one;
		delete early;
		int rest = 0;
		for (Record * row = other->next ();  row != NULL;  row = other->next ())
		{
			delete row;
			++ rest;
		}
		Record * const endOther = other->next ();
		delete endOther;
		delete other;
		// `other` is a separate iterator. Deleting `early` must not change
		// the rows it produces, so it still returns the whole set.
		interleave = ! broke  &&  gotLeft == rows  &&  gotRight == rows
				&&  rest == rows  &&  had == (rows > 0);
	}
	catch (PlanError const & error)
	{
		delete plan;
		if (Record::liveCount () != recordsBefore
				||  MergeJoinIterator::liveCount () != joinsBefore
				||  tempDirs () != tempsBefore)
			return fail ("alloc scan leaked");
		return fail (error.message ());
	}
	delete plan;
	int const recordDelta = Record::liveCount () - recordsBefore;
	int const joinDelta = MergeJoinIterator::liveCount () - joinsBefore;
	int const tempDelta = tempDirs () - tempsBefore;
	printf ("EXERCISE rerun=%d interleave=%d eof=%d records=%d joins=%d temps=%d\n",
			rerun ? 1 : 0, interleave ? 1 : 0, eof ? 1 : 0,
			recordDelta, joinDelta, tempDelta);
	fflush (stdout);
	if ( ! rerun  ||  ! interleave  ||  ! eof
			||  recordDelta != 0  ||  joinDelta != 0  ||  tempDelta != 0)
		return fail ("set exercise failed");
	return 0;
} // setExercise

class ListIterator : public Iterator
{
public:
	explicit ListIterator (std::vector<Record *> rows)
		: _rows (rows), _index (0) {}
	~ListIterator ()
	{
		for (size_t i = 0;  i < _rows.size ();  ++ i)
			delete _rows [i];
	}
	Record * next ()
	{
		if (_index >= _rows.size ())
			return NULL;
		Record * const row = _rows [_index];
		_rows [_index] = NULL;
		++ _index;
		return row;
	}
private:
	std::vector<Record *> _rows;
	size_t _index;
};

class ListPlan : public Plan
{
public:
	ListPlan (std::vector<Record *> rows, int const columns)
		: _rows (rows), _columns (columns) {}
	~ListPlan ()
	{
		for (size_t i = 0;  i < _rows.size ();  ++ i)
			delete _rows [i];
	}
	Iterator * init () const
	{
		std::vector<Record *> copy;
		try
		{
			for (size_t i = 0;  i < _rows.size ();  ++ i)
				copy.push_back (_rows [i]->clone ());
			return new ListIterator (copy);
		}
		catch (...)
		{
			for (size_t i = 0;  i < copy.size ();  ++ i)
				delete copy [i];
			throw;
		}
	}
	int columnCount () const { return _columns; }
private:
	std::vector<Record *> _rows;
	int const _columns;
};

static Record * fieldRecord (char const * const text, bool const isNull)
{
	TsvField field;
	field.null = isNull;
	if ( ! isNull  &&  text != NULL)
		field.text = text;
	std::vector<TsvField> fields;
	fields.push_back (field);
	return new Record (std::move (fields));
} // fieldRecord

class HideSchemaIterator : public Iterator
{
public:
	explicit HideSchemaIterator (Iterator * const input) : _input (input) {}
	~HideSchemaIterator () { delete _input; }
	Record * next () { return _input->next (); }
private:
	Iterator * const _input;
};

class HideSchemaPlan : public Plan
{
public:
	explicit HideSchemaPlan (Plan * const input) : _input (input) {}
	~HideSchemaPlan () { delete _input; }
	Iterator * init () const
	{
		Iterator * const child = _input->init ();
		try
		{
			return new HideSchemaIterator (child);
		}
		catch (...)
		{
			delete child;
			throw;
		}
	}
	int columnCount () const { return -1; }
private:
	Plan * const _input;
};

static char const * filterLiteral (char const * const text)
{
	if (text != NULL  &&  strcmp (text, "NULLPTR") == 0)
		return NULL;
	return text;
} // filterLiteral

static bool parseFilterOp (char const * const text, int & op)
{
	if (text == NULL)
		return false;
	if (strcmp (text, "eq") == 0) { op = (int) EQ; return true; }
	if (strcmp (text, "ne") == 0) { op = (int) NE; return true; }
	if (strcmp (text, "lt") == 0) { op = (int) LT; return true; }
	if (strcmp (text, "le") == 0) { op = (int) LE; return true; }
	if (strcmp (text, "gt") == 0) { op = (int) GT; return true; }
	if (strcmp (text, "ge") == 0) { op = (int) GE; return true; }
	if (strcmp (text, "contains") == 0) { op = (int) CONTAINS; return true; }
	if (strcmp (text, "isnull") == 0) { op = (int) IS_NULL; return true; }
	if (strcmp (text, "notnull") == 0) { op = (int) NOT_NULL; return true; }
	// Kept as an int so the plan can reject it without loading an invalid Op.
	if (strcmp (text, "bad") == 0) { op = 99; return true; }
	return false;
} // parseFilterOp

static int filterFaultCode (char const * const name)
{
	if (name == NULL)
		return -1;
	if (strcmp (name, "prefix") == 0) return 1;
	if (strcmp (name, "reverse") == 0) return 2;
	if (strcmp (name, "nenull") == 0) return 3;
	if (strcmp (name, "containseq") == 0) return 4;
	if (strcmp (name, "emptymiss") == 0) return 5;
	if (strcmp (name, "swapnull") == 0) return 6;
	if (strcmp (name, "drop") == 0) return 7;
	if (strcmp (name, "dup") == 0) return 8;
	if (strcmp (name, "mutate") == 0) return 9;
	if (strcmp (name, "swap") == 0) return 10;
	if (strcmp (name, "preskip") == 0) return 11;
	if (strcmp (name, "droplast") == 0) return 12;
	if (strcmp (name, "keepfail") == 0) return 13;
	return -1;
} // filterFaultCode

static void writeFilterRow (FILE * const file, Record const & row)
{
	if ( ! row.isTsv ())
	{
		if (row.fixedBytes () != NULL  &&  row.size () > 0)
			fwrite (row.fixedBytes (), 1, row.size (), file);
		fputc ('\n', file);
		return;
	}
	std::vector<TsvField> const & fields = row.tsvFields ();
	for (size_t i = 0;  i < fields.size ();  ++ i)
	{
		if (i != 0)
			fputc ('\t', file);
		if (fields [i].null)
			fputs ("\\N", file);
		else if ( ! fields [i].text.empty ())
			fwrite (fields [i].text.data (), 1, fields [i].text.size (), file);
	}
	fputc ('\n', file);
} // writeFilterRow

static std::string filterRowText (Record const & row)
{
	std::string text;
	if ( ! row.isTsv ())
	{
		if (row.fixedBytes () != NULL  &&  row.size () > 0)
			text.append (reinterpret_cast <char const *> (row.fixedBytes ()), row.size ());
		return text;
	}
	std::vector<TsvField> const & fields = row.tsvFields ();
	for (size_t i = 0;  i < fields.size ();  ++ i)
	{
		if (i != 0)
			text.push_back ('\t');
		if (fields [i].null)
			text.append ("\\N");
		else
			text.append (fields [i].text);
	}
	return text;
} // filterRowText

static FilterIterator * filterOf (Iterator * const it)
{
	FilterIterator * const direct = dynamic_cast <FilterIterator *> (it);
	if (direct != NULL)
		return direct;
	WitnessIterator * const witness = dynamic_cast <WitnessIterator *> (it);
	if (witness == NULL)
		return NULL;
	return dynamic_cast <FilterIterator *> (witness->input ());
} // filterOf

static int reportFilter (char const * const opText, int const column, char const * const point,
		int const rows, unsigned long long const reads, int const peak,
		unsigned long long const runs, int const verified,
		int const liveBefore, int const itersBefore, char const * const error)
{
	int const liveAfter = Record::liveCount ();
	int const itersAfter = FilterIterator::liveCount ();
	printf ("OP %s\n", opText != NULL ? opText : "?");
	printf ("COLUMN %d\n", column);
	printf ("POINT %s\n", point != NULL ? point : "?");
	printf ("ROWS %d\n", rows);
	printf ("READS %llu\n", reads);
	printf ("PEAK %d\n", peak);
	printf ("RUNS %llu\n", runs);
	printf ("VERIFIED %d\n", verified);
	printf ("LIVE before=%d after=%d\n", liveBefore, liveAfter);
	printf ("ITERS before=%d after=%d\n", itersBefore, itersAfter);
	fflush (stdout);
	if (liveAfter != liveBefore  ||  itersAfter != itersBefore)
		return fail ("cleanup failed");
	if (error != NULL)
		return fail (error);
	printf ("RESULT ok\n");
	fflush (stdout);
	return 0;
} // reportFilter

static Plan * ownWitness (Plan * const input)
{
	try
	{
		return new WitnessPlan (input);
	}
	catch (...)
	{
		delete input;
		throw;
	}
} // ownWitness

// Holds the FilterPlan block until the constructor finishes. operator new
// can throw before the constructor starts; that path has not taken input.
// A constructor that starts and then throws deletes input itself.
class FilterStorage
{
public:
	FilterStorage () : _memory (NULL) {}
	~FilterStorage ()
	{
		if (_memory != NULL)
			::operator delete (_memory);
	}
	void allocate ()
	{
		_memory = ::operator new (sizeof (FilterPlan));
	}
	void * get () const { return _memory; }
	FilterPlan * handoff ()
	{
		FilterPlan * const plan = static_cast <FilterPlan *> (_memory);
		_memory = NULL;
		return plan;
	}
private:
	void * _memory;
};

static Plan * ownFilter (Plan * const input, int const column, int const op, char const * const value)
{
	FilterStorage storage;
	try
	{
		storage.allocate ();
	}
	catch (...)
	{
		delete input;
		throw;
	}
	try
	{
		new (storage.get ()) FilterPlan (input, column, op, value);
	}
	catch (...)
	{
		// The constructor already deleted input. Storage releases the block.
		throw;
	}
	return storage.handoff ();
} // ownFilter

class CountedIterator : public Iterator
{
public:
	CountedIterator () { ++ _live; ++ _born; }
	~CountedIterator () { -- _live; ++ _dead; }
	Record * next () { return NULL; }
	static int live () { return _live; }
	static int born () { return _born; }
	static int dead () { return _dead; }
	static void reset () { _live = 0; _born = 0; _dead = 0; }
private:
	static int _live;
	static int _born;
	static int _dead;
};

int CountedIterator::_live = 0;
int CountedIterator::_born = 0;
int CountedIterator::_dead = 0;

class CountedPlan : public Plan
{
public:
	CountedPlan () { ++ _live; ++ _born; }
	~CountedPlan () { -- _live; ++ _dead; }
	Iterator * init () const { return new CountedIterator (); }
	int columnCount () const { return 1; }
	static int live () { return _live; }
	static int born () { return _born; }
	static int dead () { return _dead; }
	static void reset () { _live = 0; _born = 0; _dead = 0; }
private:
	static int _live;
	static int _born;
	static int _dead;
};

int CountedPlan::_live = 0;
int CountedPlan::_born = 0;
int CountedPlan::_dead = 0;

static Plan * buildWitnessFilter (Plan * const input, int const column, int const op,
		char const * const value)
{
	Plan * const inner = ownWitness (input);
	Plan * const filter = ownFilter (inner, column, op, value);
	return ownWitness (filter);
} // buildWitnessFilter

static int consumeFilter (Plan * plan, char const * const outPath, int const limit,
		char const * const opText, int const column, char const * const point,
		int const liveBefore, int const itersBefore)
{
	Iterator * it = NULL;
	FILE * file = NULL;
	int rows = 0;
	unsigned long long reads = 0;
	int peak = 0;
	int verified = 0;
	unsigned long long runs = 0;
	std::string error;
	try
	{
		if (outPath != NULL  &&  outPath [0] != '\0')
		{
			file = fopen (outPath, "w");
			if (file == NULL)
				throw PlanError ("cannot write filter output");
		}
		it = plan->init ();
		while (limit <= 0  ||  rows < limit)
		{
			Record * const row = it->next ();
			if (row == NULL)
				break;
			if (file != NULL)
			{
				writeFilterRow (file, * row);
				fflush (file);
			}
			delete row;
			++ rows;
		}
	}
	catch (PlanError const & err)
	{
		error = err.message ();
	}
	catch (std::bad_alloc const &)
	{
		error = "bad_alloc";
	}
	if (it != NULL)
	{
		WitnessPlan * const top = dynamic_cast <WitnessPlan *> (plan);
		WitnessIterator * const topIt = dynamic_cast <WitnessIterator *> (it);
		if (top != NULL  &&  topIt != NULL
				&&  top->sortVerified ()  &&  topIt->sortVerified ())
			verified = 1;
		FilterIterator * const filter = filterOf (it);
		if (filter != NULL)
		{
			reads = filter->childReads ();
			peak = filter->peakLive ();
			Iterator * child = filter->input ();
			SortIterator * sort = dynamic_cast <SortIterator *> (child);
			if (sort == NULL)
			{
				WitnessIterator * const mid = dynamic_cast <WitnessIterator *> (child);
				if (mid != NULL)
					sort = dynamic_cast <SortIterator *> (mid->input ());
			}
			if (sort != NULL)
				runs = sort->initialRunCount ();
		}
	}
	if (file != NULL)
		fclose (file);
	delete it;
	it = NULL;
	delete plan;
	plan = NULL;
	return reportFilter (opText, column, point, rows, reads, peak, runs, verified,
			liveBefore, itersBefore, error.empty () ? NULL : error.c_str ());
} // consumeFilter

static std::vector<std::string> drainFilterText (Iterator & it, FILE * const file)
{
	std::vector<std::string> rows;
	for (;;)
	{
		Record * const row = it.next ();
		if (row == NULL)
			break;
		rows.push_back (filterRowText (* row));
		if (file != NULL)
			writeFilterRow (file, * row);
		delete row;
	}
	return rows;
} // drainFilterText

static int filterExercise (char const * const path, char const * const outPath,
		int const column, int const op, char const * const opText, char const * const value,
		char const * const mode)
{
	int const liveBefore = Record::liveCount ();
	int const itersBefore = FilterIterator::liveCount ();
	Plan * plan = NULL;
	Iterator * first = NULL;
	Iterator * second = NULL;
	FILE * file = NULL;
	std::string error;
	int verified = 0;
	unsigned long long reads = 0;
	int peak = 0;
	int rows = 0;
	bool stable = false;
	bool matched = false;
	try
	{
		plan = buildWitnessFilter (new ScanPlan (path), column, op, value);
		file = fopen (outPath, "w");
		if (file == NULL)
			throw PlanError ("cannot write filter output");
		if (strcmp (mode, "eof") == 0)
		{
			first = plan->init ();
			std::vector<std::string> const got = drainFilterText (* first, file);
			rows = (int) got.size ();
			Record * const again = first->next ();
			if (again != NULL)
				throw PlanError ("filter reread after EOF");
			FilterIterator * const filter = filterOf (first);
			unsigned long long const after = filter != NULL ? filter->childReads () : 0;
			Record * const third = first->next ();
			if (third != NULL)
				throw PlanError ("filter reread after EOF");
			unsigned long long const still = filter != NULL ? filter->childReads () : 1;
			stable = again == NULL  &&  third == NULL  &&  after == still;
			reads = still;
			if (filter != NULL)
				peak = filter->peakLive ();
			WitnessPlan * const top = dynamic_cast <WitnessPlan *> (plan);
			WitnessIterator * const topIt = dynamic_cast <WitnessIterator *> (first);
			if (top != NULL  &&  topIt != NULL
					&&  top->sortVerified ()  &&  topIt->sortVerified ())
				verified = 1;
			matched = stable;
		}
		else if (strcmp (mode, "rerun") == 0)
		{
			first = plan->init ();
			std::vector<std::string> const left = drainFilterText (* first, NULL);
			delete first;
			first = NULL;
			second = plan->init ();
			std::vector<std::string> const right = drainFilterText (* second, file);
			rows = (int) right.size ();
			matched = left == right;
			WitnessPlan * const top = dynamic_cast <WitnessPlan *> (plan);
			WitnessIterator * const topIt = dynamic_cast <WitnessIterator *> (second);
			if (top != NULL  &&  topIt != NULL
					&&  top->sortVerified ()  &&  topIt->sortVerified ())
				verified = 1;
			FilterIterator * const filter = filterOf (second);
			if (filter != NULL)
			{
				reads = filter->childReads ();
				peak = filter->peakLive ();
			}
		}
		else if (strcmp (mode, "interleave") == 0)
		{
			first = plan->init ();
			second = plan->init ();
			std::vector<std::string> left;
			std::vector<std::string> right;
			for (;;)
			{
				Record * const a = first->next ();
				Record * const b = second->next ();
				if (a == NULL  &&  b == NULL)
					break;
				if (a == NULL  ||  b == NULL)
				{
					delete a;
					delete b;
					throw PlanError ("filter iterators diverged");
				}
				left.push_back (filterRowText (* a));
				right.push_back (filterRowText (* b));
				writeFilterRow (file, * a);
				delete a;
				delete b;
			}
			rows = (int) left.size ();
			matched = left == right;
			WitnessPlan * const top = dynamic_cast <WitnessPlan *> (plan);
			WitnessIterator * const topIt = dynamic_cast <WitnessIterator *> (first);
			WitnessIterator * const other = dynamic_cast <WitnessIterator *> (second);
			if (top != NULL  &&  topIt != NULL  &&  other != NULL
					&&  top->sortVerified ()  &&  topIt->sortVerified ()
					&&  other->sortVerified ())
				verified = 1;
			FilterIterator * const filter = filterOf (first);
			if (filter != NULL)
			{
				reads = filter->childReads ();
				peak = filter->peakLive ();
			}
		}
		else
			throw PlanError ("unknown filter exercise");
		if ( ! matched)
			throw PlanError ("filter exercise mismatch");
	}
	catch (PlanError const & err)
	{
		error = err.message ();
	}
	catch (std::bad_alloc const &)
	{
		error = "bad_alloc";
	}
	if (file != NULL)
		fclose (file);
	delete first;
	delete second;
	delete plan;
	int const status = reportFilter (opText, column, mode, rows, reads, peak, 0, verified,
			liveBefore, itersBefore, error.empty () ? NULL : error.c_str ());
	if (status == 0)
	{
		printf ("MATCH 1\n");
		fflush (stdout);
	}
	return status;
} // filterExercise

static int filterAllocScan (char const * const path, int const column, int const op,
		char const * const opText, char const * const value)
{
	int const recordsBefore = Record::liveCount ();
	int const itersBefore = FilterIterator::liveCount ();
	int const allocBefore = outstandingNew ();
	if ( ! newFailAvailable ())
	{
		Plan * plan = NULL;
		Iterator * it = NULL;
		try
		{
			plan = buildWitnessFilter (new ScanPlan (path), column, op, value);
			it = plan->init ();
			for (Record * row = it->next ();  row != NULL;  row = it->next ())
				delete row;
		}
		catch (...)
		{
			delete it;
			delete plan;
			return fail ("filter alloc scan threw");
		}
		delete it;
		delete plan;
		if (Record::liveCount () != recordsBefore
				||  FilterIterator::liveCount () != itersBefore)
			return fail ("alloc scan leaked");
		printf ("OP %s\nCOLUMN %d\nPOINT alloc-scan\n", opText, column);
		printf ("ALLOCSCAN tracked=0 failures=0 cleaned=1\n");
		printf ("ALLOCS before=%d after=%d\n", allocBefore, outstandingNew ());
		printf ("NOTE operator-new failure scan was not run\n");
		printf ("LIVE before=%d after=%d\n", recordsBefore, Record::liveCount ());
		printf ("ITERS before=%d after=%d\n", itersBefore, FilterIterator::liveCount ());
		fflush (stdout);
		return 0;
	}
	for (int n = 1;  n < 4000;  ++ n)
	{
		int const liveNow = Record::liveCount ();
		int const itersNow = FilterIterator::liveCount ();
		int const allocNow = outstandingNew ();
		armNewFail (n);
		Plan * plan = NULL;
		Iterator * it = NULL;
		bool finished = false;
		try
		{
			plan = buildWitnessFilter (new ScanPlan (path), column, op, value);
			it = plan->init ();
			for (;;)
			{
				Record * const row = it->next ();
				if (row == NULL)
				{
					finished = true;
					break;
				}
				delete row;
			}
		}
		catch (std::bad_alloc const &)
		{
		}
		catch (PlanError const &)
		{
		}
		disarmNewFail ();
		delete it;
		it = NULL;
		delete plan;
		plan = NULL;
		if (Record::liveCount () != liveNow
				||  FilterIterator::liveCount () != itersNow
				||  outstandingNew () != allocNow)
		{
			printf ("ALLOCSCAN tracked=1 failures=%d cleaned=0 at=%d\n", n - 1, n);
			printf ("LIVE before=%d after=%d\n", liveNow, Record::liveCount ());
			printf ("ALLOCS before=%d after=%d\n", allocNow, outstandingNew ());
			fflush (stdout);
			return fail ("alloc scan leaked");
		}
		if (finished)
		{
			if (Record::liveCount () != recordsBefore
					||  FilterIterator::liveCount () != itersBefore
					||  outstandingNew () != allocBefore)
				return fail ("alloc scan leaked");
			printf ("OP %s\nCOLUMN %d\nPOINT alloc-scan\n", opText, column);
			printf ("ALLOCSCAN tracked=1 failures=%d cleaned=1\n", n - 1);
			printf ("ALLOCS before=%d after=%d\n", allocBefore, outstandingNew ());
			printf ("NOTE scan covered plan literal and iterator allocation\n");
			printf ("LIVE before=%d after=%d\n", recordsBefore, Record::liveCount ());
			printf ("ITERS before=%d after=%d\n", itersBefore, FilterIterator::liveCount ());
			fflush (stdout);
			return 0;
		}
	}
	return fail ("alloc scan did not finish");
} // filterAllocScan

static void resetCounted ()
{
	CountedPlan::reset ();
	CountedIterator::reset ();
} // resetCounted

static int countMismatch (char const * const point, char const * const stage,
		int const planBorn, int const planDead, int const planLive,
		int const iterBorn, int const iterDead, int const iterLive)
{
	printf ("POINT %s\n", point);
	printf ("STAGE %s\n", stage);
	printf ("CHILD born=%d dead=%d live=%d\n",
			CountedPlan::born (), CountedPlan::dead (), CountedPlan::live ());
	printf ("ITER born=%d dead=%d live=%d\n",
			CountedIterator::born (), CountedIterator::dead (), CountedIterator::live ());
	printf ("FILTER_ITERS %d\n", FilterIterator::liveCount ());
	fflush (stdout);
	if (CountedPlan::born () != planBorn  ||  CountedPlan::dead () != planDead
			||  CountedPlan::live () != planLive
			||  CountedIterator::born () != iterBorn
			||  CountedIterator::dead () != iterDead
			||  CountedIterator::live () != iterLive
			||  FilterIterator::liveCount () != 0)
		return fail ("cleanup failed");
	return 0;
} // countMismatch

static Plan * countedWitness ()
{
	return new WitnessPlan (new CountedPlan ());
} // countedWitness

static int filterCleanup ()
{
	char longLiteral [81];
	memset (longLiteral, 'Q', 80);
	longLiteral [80] = '\0';

	if (newFailAvailable ())
	{
		resetCounted ();
		Plan * const witness = countedWitness ();
		armNewFail (1);
		try
		{
			Plan * const filter = ownFilter (witness, 0, (int) EQ, "x");
			disarmNewFail ();
			delete filter;
			return fail ("object allocation did not fail");
		}
		catch (std::bad_alloc const &)
		{
			disarmNewFail ();
		}
		if (countMismatch ("object-alloc", "released", 1, 1, 0, 0, 0, 0) != 0)
			return 1;
		printf ("ERROR bad_alloc\n");

		resetCounted ();
		Plan * const literalWitness = countedWitness ();
		armNewFail (2);
		try
		{
			Plan * const filter = ownFilter (literalWitness, 0, (int) EQ, longLiteral);
			disarmNewFail ();
			delete filter;
			return fail ("literal allocation did not fail");
		}
		catch (std::bad_alloc const &)
		{
			disarmNewFail ();
		}
		if (countMismatch ("literal-alloc", "released", 1, 1, 0, 0, 0, 0) != 0)
			return 1;
		printf ("ERROR bad_alloc\n");

		resetCounted ();
		Plan * filter = ownFilter (countedWitness (), 0, (int) EQ, "x");
		armNewFail (3);
		try
		{
			Iterator * const it = filter->init ();
			disarmNewFail ();
			delete it;
			delete filter;
			return fail ("iterator allocation did not fail");
		}
		catch (std::bad_alloc const &)
		{
			disarmNewFail ();
		}
		if (countMismatch ("iterator-alloc", "held", 1, 0, 1, 1, 1, 0) != 0)
		{
			delete filter;
			return 1;
		}
		delete filter;
		filter = NULL;
		if (countMismatch ("iterator-alloc", "released", 1, 1, 0, 1, 1, 0) != 0)
			return 1;
		printf ("ERROR bad_alloc\n");
	}
	else
	{
		printf ("NOTE operator-new failure injection was not run\n");
		fflush (stdout);
	}

	resetCounted ();
	try
	{
		Plan * const filter = ownFilter (countedWitness (), -1, (int) EQ, "x");
		delete filter;
		return fail ("invalid column was accepted");
	}
	catch (PlanError const & err)
	{
		if (countMismatch ("invalid-column", "released", 1, 1, 0, 0, 0, 0) != 0)
			return 1;
		printf ("ERROR %s\n", err.message ());
	}

	resetCounted ();
	try
	{
		Plan * const filter = ownFilter (countedWitness (), 0, (int) EQ, NULL);
		delete filter;
		return fail ("missing literal was accepted");
	}
	catch (PlanError const & err)
	{
		if (countMismatch ("missing-value", "released", 1, 1, 0, 0, 0, 0) != 0)
			return 1;
		printf ("ERROR %s\n", err.message ());
	}

	printf ("RESULT ok\n");
	fflush (stdout);
	return 0;
} // filterCleanup

static int filterCommand (int argc, char * argv [])
{
	if (argc < 2  ||  strncmp (argv [1], "filter-", 7) != 0)
		return -1;
	cs764_filter_fault = 0;
	char const * const mode = argv [1];
	int const liveBefore = Record::liveCount ();
	int const itersBefore = FilterIterator::liveCount ();
	try
	{
		if (strcmp (mode, "filter-run") == 0  &&  argc == 8)
		{
			int op;
			if ( ! parseFilterOp (argv [5], op))
				return fail ("unknown filter operator");
			int const column = atoi (argv [4]);
			int const limit = atoi (argv [7]);
			Plan * plan = NULL;
			try
			{
				plan = buildWitnessFilter (new ScanPlan (argv [2]), column, op,
						filterLiteral (argv [6]));
			}
			catch (PlanError const & err)
			{
				return reportFilter (argv [5], column, "constructor", 0, 0, 0, 0, 0,
						liveBefore, itersBefore, err.message ());
			}
			return consumeFilter (plan, argv [3], limit, argv [5], column, "run",
					liveBefore, itersBefore);
		}
		if (strcmp (mode, "filter-fault") == 0  &&  argc == 8)
		{
			int op;
			if ( ! parseFilterOp (argv [5], op))
				return fail ("unknown filter operator");
			int const fault = filterFaultCode (argv [7]);
			if (fault < 0)
				return fail ("unknown filter fault");
			int const column = atoi (argv [4]);
			cs764_filter_fault = fault;
			Plan * const plan = buildWitnessFilter (new ScanPlan (argv [2]), column, op,
					filterLiteral (argv [6]));
			int const status = consumeFilter (plan, argv [3], 0, argv [5], column, argv [7],
					liveBefore, itersBefore);
			cs764_filter_fault = 0;
			return status;
		}
		if (strcmp (mode, "filter-child") == 0  &&  argc == 9)
		{
			int op;
			if ( ! parseFilterOp (argv [5], op))
				return fail ("unknown filter operator");
			int const column = atoi (argv [4]);
			bool const atInit = strcmp (argv [7], "init") == 0;
			int const succeed = atoi (argv [8]);
			char const * point = "child-next";
			if (atInit)
				point = "child-init";
			else if (strcmp (argv [7], "after") == 0)
				point = "child-next-after";
			else if (strcmp (argv [7], "eof") == 0)
				point = "child-eof";
			Plan * const scan = new ScanPlan (argv [2]);
			Plan * boom = NULL;
			try
			{
				boom = new BoomPlan (scan, atInit, succeed);
			}
			catch (...)
			{
				delete scan;
				throw;
			}
			Plan * const plan = buildWitnessFilter (boom, column, op, filterLiteral (argv [6]));
			return consumeFilter (plan, argv [3], 0, argv [5], column, point,
					liveBefore, itersBefore);
		}
		if (strcmp (mode, "filter-exercise") == 0  &&  argc == 8)
		{
			int op;
			if ( ! parseFilterOp (argv [5], op))
				return fail ("unknown filter operator");
			return filterExercise (argv [2], argv [3], atoi (argv [4]), op, argv [5],
					filterLiteral (argv [6]), argv [7]);
		}
		if (strcmp (mode, "filter-cleanup") == 0  &&  argc == 2)
			return filterCleanup ();
		if (strcmp (mode, "filter-alloc") == 0  &&  argc == 6)
		{
			int op;
			if ( ! parseFilterOp (argv [4], op))
				return fail ("unknown filter operator");
			return filterAllocScan (argv [2], atoi (argv [3]), op, argv [4],
					filterLiteral (argv [5]));
		}
		if (strcmp (mode, "filter-unknown") == 0  &&  argc == 7)
		{
			int op;
			if ( ! parseFilterOp (argv [5], op))
				return fail ("unknown filter operator");
			int const column = atoi (argv [4]);
			Plan * const scan = new ScanPlan (argv [2]);
			Plan * hidden = NULL;
			try
			{
				hidden = new HideSchemaPlan (scan);
			}
			catch (...)
			{
				delete scan;
				throw;
			}
			Plan * const plan = buildWitnessFilter (hidden, column, op, filterLiteral (argv [6]));
			return consumeFilter (plan, argv [3], 0, argv [5], column, "unknown-schema",
					liveBefore, itersBefore);
		}
		if (strcmp (mode, "filter-fixed") == 0  &&  argc == 8)
		{
			int op;
			if ( ! parseFilterOp (argv [5], op))
				return fail ("unknown filter operator");
			unsigned const count = (unsigned) strtoul (argv [3], NULL, 10);
			unsigned const size = (unsigned) strtoul (argv [4], NULL, 10);
			int const column = atoi (argv [6]);
			Plan * plan = NULL;
			try
			{
				plan = buildWitnessFilter (
						new ScanPlan ((RowCount) count, (RowSize) size, NULL),
						column, op, filterLiteral (argv [7]));
			}
			catch (PlanError const & err)
			{
				return reportFilter (argv [5], column, "fixed", 0, 0, 0, 0, 0,
						liveBefore, itersBefore, err.message ());
			}
			return consumeFilter (plan, argv [2], 0, argv [5], column, "fixed",
					liveBefore, itersBefore);
		}
		if (strcmp (mode, "filter-sort") == 0  &&  argc == 8)
		{
			int op;
			if ( ! parseFilterOp (argv [5], op))
				return fail ("unknown filter operator");
			int const column = atoi (argv [4]);
			int const key = atoi (argv [7]);
			std::vector<int> keys;
			keys.push_back (key);
			Plan * const filter = buildWitnessFilter (new ScanPlan (argv [2]), column, op,
					filterLiteral (argv [6]));
			Plan * const mid = ownWitness (filter);
			Plan * sorted = NULL;
			try
			{
				sorted = new SortPlan (mid, keys, PLAIN, ALL_ROWS);
			}
			catch (...)
			{
				// SortPlan deletes mid when its constructor throws.
				throw;
			}
			Plan * const plan = ownWitness (sorted);
			return consumeFilter (plan, argv [3], 0, argv [5], column, "sort",
					liveBefore, itersBefore);
		}
		if (strcmp (mode, "filter-count") == 0  &&  argc == 8)
		{
			int op;
			if ( ! parseFilterOp (argv [5], op))
				return fail ("unknown filter operator");
			int const column = atoi (argv [4]);
			int const key = atoi (argv [7]);
			std::vector<int> keys;
			keys.push_back (key);
			Plan * const filter = buildWitnessFilter (new ScanPlan (argv [2]), column, op,
					filterLiteral (argv [6]));
			Plan * const mid = ownWitness (filter);
			Plan * counted = NULL;
			try
			{
				counted = new SortPlan (mid, keys, COUNT, ALL_ROWS);
			}
			catch (...)
			{
				// SortPlan deletes mid when its constructor throws.
				throw;
			}
			Plan * const plan = ownWitness (counted);
			return consumeFilter (plan, argv [3], 0, argv [5], column, "count",
					liveBefore, itersBefore);
		}
		if (strcmp (mode, "filter-double") == 0  &&  argc == 10)
		{
			int firstOp;
			int secondOp;
			if ( ! parseFilterOp (argv [5], firstOp)  ||  ! parseFilterOp (argv [8], secondOp))
				return fail ("unknown filter operator");
			int const firstColumn = atoi (argv [4]);
			int const secondColumn = atoi (argv [7]);
			Plan * const inner = buildWitnessFilter (new ScanPlan (argv [2]), firstColumn, firstOp,
					filterLiteral (argv [6]));
			Plan * const outer = buildWitnessFilter (inner, secondColumn, secondOp,
					filterLiteral (argv [9]));
			std::string const label = std::string (argv [5]) + "+" + argv [8];
			return consumeFilter (outer, argv [3], 0, label.c_str (), firstColumn, "double",
					liveBefore, itersBefore);
		}
		if (strcmp (mode, "filter-join") == 0  &&  argc == 8)
		{
			int op;
			if ( ! parseFilterOp (argv [6], op))
				return fail ("unknown filter operator");
			int const column = atoi (argv [5]);
			std::vector<int> keys;
			keys.push_back (0);
			Plan * const left = buildWitnessFilter (new ScanPlan (argv [2]), column, op,
					filterLiteral (argv [7]));
			Plan * const right = ownWitness (new ScanPlan (argv [3]));
			Plan * joined = NULL;
			try
			{
				joined = new MergeJoinPlan (left, right, keys, keys, INNER);
			}
			catch (...)
			{
				delete left;
				delete right;
				throw;
			}
			Plan * const plan = ownWitness (joined);
			return consumeFilter (plan, argv [4], 0, argv [6], column, "join",
					liveBefore, itersBefore);
		}
		if (strcmp (mode, "filter-outer") == 0  &&  argc == 8)
		{
			int op;
			if ( ! parseFilterOp (argv [6], op))
				return fail ("unknown filter operator");
			int const column = atoi (argv [5]);
			std::vector<int> keys;
			keys.push_back (0);
			Plan * const left = ownWitness (new ScanPlan (argv [2]));
			Plan * const right = ownWitness (new ScanPlan (argv [3]));
			Plan * joined = NULL;
			try
			{
				joined = new MergeJoinPlan (left, right, keys, keys, FULL_OUTER);
			}
			catch (...)
			{
				delete left;
				delete right;
				throw;
			}
			Plan * const filtered = ownFilter (ownWitness (joined), column, op,
					filterLiteral (argv [7]));
			Plan * const plan = ownWitness (filtered);
			return consumeFilter (plan, argv [4], 0, argv [6], column, "outer",
					liveBefore, itersBefore);
		}
		if (strcmp (mode, "filter-empty-key") == 0  &&  argc == 7)
		{
			int op;
			if ( ! parseFilterOp (argv [4], op))
				return fail ("unknown filter operator");
			int const column = atoi (argv [3]);
			int const key = atoi (argv [6]);
			std::vector<int> keys;
			keys.push_back (key);
			Plan * const filter = buildWitnessFilter (new ScanPlan (argv [2]), column, op,
					filterLiteral (argv [5]));
			try
			{
				Plan * const sorted = new SortPlan (filter, keys, PLAIN, ALL_ROWS);
				delete sorted;
				return fail ("out of range sort key was accepted");
			}
			catch (PlanError const & err)
			{
				return reportFilter (argv [4], column, "empty-key", 0, 0, 0, 0, 0,
						liveBefore, itersBefore, err.message ());
			}
		}
		if (strcmp (mode, "filter-mem") == 0  &&  argc == 6)
		{
			int op;
			if ( ! parseFilterOp (argv [4], op))
				return fail ("unknown filter operator");
			int const column = atoi (argv [3]);
			std::vector<Record *> rows;
			rows.push_back (fieldRecord ("", false));
			rows.push_back (fieldRecord ("Ann", false));
			rows.push_back (fieldRecord (NULL, true));
			rows.push_back (fieldRecord ("Anna", false));
			Plan * const list = new ListPlan (rows, 1);
			Plan * plan = NULL;
			try
			{
				plan = buildWitnessFilter (list, column, op, filterLiteral (argv [5]));
			}
			catch (PlanError const & err)
			{
				return reportFilter (argv [4], column, "memory", 0, 0, 0, 0, 0,
						liveBefore, itersBefore, err.message ());
			}
			return consumeFilter (plan, argv [2], 0, argv [4], column, "memory",
					liveBefore, itersBefore);
		}
		if (strcmp (mode, "filter-spill") == 0  &&  argc == 7)
		{
			int op;
			if ( ! parseFilterOp (argv [5], op))
				return fail ("unknown filter operator");
			int const column = atoi (argv [4]);
			std::vector<int> keys;
			keys.push_back (0);
			// The sort is the filter's child. A witness around the sort would
			// demand an input summary the raw scan does not have.
			Plan * const scan = new ScanPlan (argv [2]);
			Plan * sorted = NULL;
			try
			{
				sorted = new SortPlan (scan, keys, PLAIN, ALL_ROWS);
			}
			catch (...)
			{
				throw;
			}
			Plan * const filter = ownFilter (sorted, column, op, filterLiteral (argv [6]));
			Plan * const plan = ownWitness (filter);
			return consumeFilter (plan, argv [3], 0, argv [5], column, "spill",
					liveBefore, itersBefore);
		}
	}
	catch (PlanError const & err)
	{
		return reportFilter ("?", -1, mode, 0, 0, 0, 0, 0,
				liveBefore, itersBefore, err.message ());
	}
	catch (std::bad_alloc const &)
	{
		return reportFilter ("?", -1, mode, 0, 0, 0, 0, 0,
				liveBefore, itersBefore, "bad_alloc");
	}
	return -1;
} // filterCommand

static void writeTextFile (char const * const path, std::string const & text)
{
	FILE * const file = fopen (path, "w");
	if (file == NULL)
		throw PlanError ("cannot write peek fixture");
	if (fwrite (text.data (), 1, text.size (), file) != text.size ()
			||  fclose (file) != 0)
		throw PlanError ("cannot write peek fixture");
} // writeTextFile

static std::string flattenRow (Record const & row)
{
	std::string text;
	std::vector<TsvField> const & fields = row.tsvFields ();
	for (size_t i = 0;  i < fields.size ();  ++ i)
	{
		if (i != 0)
			text.push_back ('\t');
		if (fields [i].null)
			text += "\\N";
		else
			text += fields [i].text;
	}
	return text;
} // flattenRow

static int collectJoinRows (Iterator * const it, std::vector<std::string> & rows,
		bool const peekEach)
{
	if ( ! peekEach)
	{
		for (;;)
		{
			Record * const row = it->next ();
			if (row == NULL)
				return 0;
			rows.push_back (flattenRow (* row));
			delete row;
		}
	}
	for (;;)
	{
		InputPeek const probe = it->peekNext (~(uint64_t) 0);
		if (probe.kind == InputPeekEof)
			break;
		if (probe.kind != InputPeekKnown)
			return fail ("join forecast did not size the next output");
		Record * const row = it->next ();
		if (row == NULL)
			return fail ("peek then next dropped a join row");
		if ((uint64_t) row->accountedBytes () > probe.bytes)
		{
			delete row;
			return fail ("join forecast bound was below the output");
		}
		rows.push_back (flattenRow (* row));
		delete row;
	}
	Record * const end = it->next ();
	if (end != NULL)
	{
		delete end;
		return fail ("peek eof still produced a join row");
	}
	return 0;
} // collectJoinRows

static int drainJoinPlan (Plan * plan, std::vector<std::string> & rows, bool const peekEach)
{
	Iterator * it = NULL;
	try
	{
		it = plan->init ();
		int const status = collectJoinRows (it, rows, peekEach);
		WitnessIterator * const wrapped = dynamic_cast <WitnessIterator *> (it);
		WitnessPlan * const witness = dynamic_cast <WitnessPlan *> (plan);
		if (status != 0)
		{
			delete it;
			delete plan;
			return status;
		}
		if (wrapped == NULL  ||  witness == NULL
				||  ! wrapped->sortVerified ()  ||  ! witness->sortVerified ())
		{
			delete it;
			delete plan;
			return fail ("join witness did not verify");
		}
		delete it;
		delete plan;
		return 0;
	}
	catch (PlanError const & error)
	{
		delete it;
		delete plan;
		return fail (error.message ());
	}
	catch (...)
	{
		delete it;
		delete plan;
		return fail ("join forecast threw");
	}
} // drainJoinPlan

static Plan * witnessedJoin (char const * const left, char const * const right,
		std::vector<int> const & leftKeys, std::vector<int> const & rightKeys,
		JoinType const kind)
{
	return new WitnessPlan (new MergeJoinPlan (new ScanPlan (left), new ScanPlan (right),
			leftKeys, rightKeys, kind));
} // witnessedJoin

static int compareJoinModes (char const * const name, char const * const left,
		char const * const right, std::vector<int> const & leftKeys,
		std::vector<int> const & rightKeys, JoinType const kind,
		bool const compareSortOrder)
{
	std::vector<std::string> direct;
	std::vector<std::string> peeked;
	std::vector<std::string> sortedRows;
	if (drainJoinPlan (witnessedJoin (left, right, leftKeys, rightKeys, kind),
			direct, false) != 0)
		return 1;
	if (drainJoinPlan (witnessedJoin (left, right, leftKeys, rightKeys, kind),
			peeked, true) != 0)
		return 1;
	Plan * const sorted = new WitnessPlan (new SortPlan (
			witnessedJoin (left, right, leftKeys, rightKeys, kind), leftKeys));
	if (drainJoinPlan (sorted, sortedRows, false) != 0)
		return 1;
	if (direct != peeked)
	{
		fprintf (stderr, "forecast %s direct=%zu peek=%zu\n",
				name, direct.size (), peeked.size ());
		return fail ("peek+next changed the join output");
	}
	if (compareSortOrder  &&  direct != sortedRows)
	{
		fprintf (stderr, "forecast %s direct=%zu sort=%zu\n",
				name, direct.size (), sortedRows.size ());
		return fail ("Join to Sort changed the join output");
	}
	if ( ! compareSortOrder  &&  direct.size () != sortedRows.size ())
	{
		fprintf (stderr, "forecast %s direct=%zu sort=%zu\n",
				name, direct.size (), sortedRows.size ());
		return fail ("Join to Sort changed the join row count");
	}
	printf ("EVIDENCE forecast %s rows=%zu\n", name, direct.size ());
	return 0;
} // compareJoinModes

static int forecastCases (char const * const dir)
{
	int const liveBefore = Record::liveCount ();
	int const tempsBefore = tempDirs ();
	std::string const z (600, 'z');
	char leftPath [512];
	char rightPath [512];
	snprintf (leftPath, sizeof leftPath, "%s/left.tsv", dir);
	snprintf (rightPath, sizeof rightPath, "%s/right.tsv", dir);
	std::vector<int> key (1, 0);
	int const rights [] = { 20, 21, 25, 30 };
	char const * const places [] = { "end", "start", "middle" };
	for (int p = 0;  p < 3;  ++ p)
	{
		for (int r = 0;  r < 4;  ++ r)
		{
			std::string left = "k\tv\n";
			std::string shortRow = "k\tshort\n";
			std::string longRow = std::string ("k\t") + z + "\n";
			if (p == 0)
				left += shortRow + longRow;
			else if (p == 1)
				left += longRow + shortRow;
			else
				left += shortRow + longRow + shortRow;
			std::string right = "k\tv\n";
			for (int i = 0;  i < rights [r];  ++ i)
			{
				char line [64];
				snprintf (line, sizeof line, "k\tp%02d\n", i);
				right += line;
			}
			writeTextFile (leftPath, left);
			writeTextFile (rightPath, right);
			char name [64];
			snprintf (name, sizeof name, "%s-rights-%d", places [p], rights [r]);
			if (compareJoinModes (name, leftPath, rightPath, key, key, INNER, true) != 0)
				return 1;
		}
	}
	{
		writeTextFile (leftPath, "a\tb\tv\nk\t1\tshort\nk\t1\t" + z + "\n");
		std::string right = "a\tb\tv\n";
		for (int i = 0;  i < 21;  ++ i)
		{
			char line [64];
			snprintf (line, sizeof line, "k\t1\tc%02d\n", i);
			right += line;
		}
		writeTextFile (rightPath, right);
		std::vector<int> keys;
		keys.push_back (0);
		keys.push_back (1);
		if (compareJoinModes ("compound", leftPath, rightPath, keys, keys, INNER, true) != 0)
			return 1;
	}
	{
		writeTextFile (leftPath, std::string ("k\tv\n\\N\tnull\nk\t") + z + "\n");
		writeTextFile (rightPath, "k\tv\n\\N\tn\nk\tok\n");
		if (compareJoinModes ("null-inner", leftPath, rightPath, key, key, INNER, true) != 0)
			return 1;
		if (compareJoinModes ("null-full", leftPath, rightPath, key, key, FULL_OUTER, false) != 0)
			return 1;
	}
	{
		writeTextFile (leftPath, "k\tv\nk\tshort\nm\ttail\n");
		writeTextFile (rightPath, "k\tv\nk\ta\nk\tb\nk\tc\nz\textra\n");
		if (compareJoinModes ("left-tail", leftPath, rightPath, key, key, LEFT_OUTER, false) != 0)
			return 1;
		if (compareJoinModes ("full-tail", leftPath, rightPath, key, key, FULL_OUTER, false) != 0)
			return 1;
	}
	{
		writeTextFile (leftPath, std::string ("k\tv\nk\tshort\nk\t") + z + "\n");
		std::string right = "k\tv\n";
		for (int i = 0;  i < 21;  ++ i)
		{
			char line [64];
			snprintf (line, sizeof line, "k\tp%02d\n", i);
			right += line;
		}
		writeTextFile (rightPath, right);
		Plan * plan = witnessedJoin (leftPath, rightPath, key, key, INNER);
		Iterator * it = NULL;
		try
		{
			it = plan->init ();
			InputPeek const zero = it->peekNext (0);
			InputPeek const small = it->peekNext (1);
			InputPeek const smallAgain = it->peekNext (1);
			if (zero.kind != InputPeekNeedRoom  ||  small.kind != InputPeekNeedRoom
					||  smallAgain.kind != InputPeekNeedRoom)
			{
				delete it;
				delete plan;
				return fail ("repeated small peek built a join output");
			}
			InputPeek const wide = it->peekNext (~(uint64_t) 0);
			if (wide.kind != InputPeekKnown)
			{
				delete it;
				delete plan;
				return fail ("wide peek after a small room was not known");
			}
			std::vector<std::string> rows;
			Record * const first = it->next ();
			if (first == NULL)
			{
				delete it;
				delete plan;
				return fail ("wide peek dropped the first join row");
			}
			rows.push_back (flattenRow (* first));
			delete first;
			if (collectJoinRows (it, rows, false) != 0)
			{
				delete it;
				delete plan;
				return 1;
			}
			delete it;
			delete plan;
			if (rows.size () != 42)
				return fail ("small room then next lost join rows");
		}
		catch (PlanError const & error)
		{
			delete it;
			delete plan;
			return fail (error.message ());
		}
		plan = new MergeJoinPlan (new ScanPlan (leftPath), new ScanPlan (rightPath),
				key, key, INNER);
		it = plan->init ();
		Record * const early = it->next ();
		delete early;
		delete it;
		delete plan;
		if (Record::liveCount () != liveBefore)
			return fail ("early join delete leaked");
	}
	{
		writeTextFile (leftPath, "k\tv\nk\tL\n");
		std::string right = "k\tv\n";
		for (int i = 0;  i < 40;  ++ i)
		{
			char line [64];
			snprintf (line, sizeof line, "k\tR%02d\n", i);
			right += line;
		}
		writeTextFile (rightPath, right);
		allocStart ();
		Plan * plan = new MergeJoinPlan (new ScanPlan (leftPath), new ScanPlan (rightPath),
				key, key, INNER);
		Iterator * it = plan->init ();
		Record * const first = it->next ();
		delete first;
		MergeJoinIterator * const join = dynamic_cast <MergeJoinIterator *> (it);
		if (first == NULL  ||  join == NULL)
		{
			delete it;
			delete plan;
			return fail ("inner peek lost its first row");
		}
		bool const spilled = join->spillFiles () >= 1;
		unsigned long long const beforeBytes = joinAllocLive ();
		InputPeek const narrow = it->peekNext (64);
		unsigned long long const afterBytes = joinAllocLive ();
		if (narrow.kind == InputPeekKnown)
		{
			delete it;
			delete plan;
			return fail ("bounded peek accepted room 64");
		}
		if (spilled  &&  allocTracked ()  &&  afterBytes >= beforeBytes + 176)
		{
			fprintf (stderr, "spilled peek live before=%llu after=%llu\n",
					beforeBytes, afterBytes);
			delete it;
			delete plan;
			return fail ("spilled peek retained an output row");
		}
		int count = 1;
		for (;;)
		{
			Record * const row = it->next ();
			if (row == NULL)
				break;
			delete row;
			++ count;
		}
		delete it;
		delete plan;
		if (count != 40)
			return fail ("bounded peek lost inner rows");
		if (spilled)
			printf ("EVIDENCE spilled-peek rows=%d live_delta=%llu\n",
					count, afterBytes >= beforeBytes ? afterBytes - beforeBytes : 0);
		else
			printf ("EVIDENCE spilled-peek rows=%d not-spilled\n", count);
	}
	{
		writeTextFile (leftPath, std::string ("k\tv\nk\t") + z + "\n");
		writeTextFile (rightPath, "k\tv\nk\tshort\n");
		JoinType const kinds [] = { LEFT_SEMI, RIGHT_SEMI, LEFT_ANTI, RIGHT_ANTI };
		char const * const names [] = { "left-semi", "right-semi", "left-anti", "right-anti" };
		for (int i = 0;  i < 4;  ++ i)
		{
			allocStart ();
			Plan * plan = new MergeJoinPlan (new ScanPlan (leftPath), new ScanPlan (rightPath),
					key, key, kinds [i]);
			Iterator * it = plan->init ();
			unsigned long long const beforeBytes = joinAllocLive ();
			InputPeek const narrow = it->peekNext (64);
			unsigned long long const afterBytes = joinAllocLive ();
			if (narrow.kind == InputPeekKnown  ||  (allocTracked ()  &&  afterBytes != beforeBytes))
			{
				delete it;
				delete plan;
				return fail ("existence peek built a long output");
			}
			int count = 0;
			for (;;)
			{
				Record * const row = it->next ();
				if (row == NULL)
					break;
				delete row;
				++ count;
			}
			delete it;
			delete plan;
			int const expect = (kinds [i] == LEFT_SEMI  ||  kinds [i] == RIGHT_SEMI) ? 1 : 0;
			if (count != expect)
				return fail ("existence peek changed the preserved rows");
			printf ("EVIDENCE existence-peek %s rows=%d\n", names [i], count);
		}
		writeTextFile (rightPath, "k\tv\nother\tshort\n");
		allocStart ();
		Plan * anti = new MergeJoinPlan (new ScanPlan (leftPath), new ScanPlan (rightPath),
				key, key, LEFT_ANTI);
		Iterator * antiIt = anti->init ();
		unsigned long long const antiBefore = joinAllocLive ();
		InputPeek const antiPeek = antiIt->peekNext (64);
		unsigned long long const antiAfter = joinAllocLive ();
		if (antiPeek.kind == InputPeekKnown
				||  (allocTracked ()  &&  antiAfter != antiBefore))
		{
			delete antiIt;
			delete anti;
			return fail ("anti peek built the long unmatched row");
		}
		Record * const antiRow = antiIt->next ();
		Record * const antiEnd = antiIt->next ();
		bool const antiOk = antiRow != NULL  &&  antiEnd == NULL
				&&  antiRow->tsvFields ().size () > 1
				&&  antiRow->tsvFields () [1].text.size () == 600;
		delete antiRow;
		delete antiEnd;
		delete antiIt;
		delete anti;
		if ( ! antiOk)
			return fail ("anti peek dropped the long unmatched row");
		printf ("EVIDENCE existence-peek unmatched-anti rows=1\n");
		writeTextFile (rightPath, std::string ("k\tv\nk\t") + z + "\n");
		SetType const sets [] = { UNION, INTERSECT, DIFFERENCE };
		char const * const setNames [] = { "union", "intersect", "difference" };
		writeTextFile (rightPath, std::string ("k\tv\nk\t") + z + "\n");
		for (int i = 0;  i < 3;  ++ i)
		{
			allocStart ();
			Plan * plan = new MergeJoinPlan (new ScanPlan (leftPath), new ScanPlan (rightPath),
					sets [i]);
			Iterator * it = plan->init ();
			unsigned long long const beforeBytes = joinAllocLive ();
			InputPeek const narrow = it->peekNext (64);
			unsigned long long const afterBytes = joinAllocLive ();
			if (narrow.kind == InputPeekKnown  ||  (allocTracked ()  &&  afterBytes != beforeBytes))
			{
				delete it;
				delete plan;
				return fail ("set peek built a long output");
			}
			int count = 0;
			for (;;)
			{
				Record * const row = it->next ();
				if (row == NULL)
					break;
				delete row;
				++ count;
			}
			delete it;
			delete plan;
			int const expect = sets [i] == DIFFERENCE ? 0 : 1;
			if (count != expect)
				return fail ("set peek changed the output count");
			printf ("EVIDENCE set-peek %s rows=%d\n", setNames [i], count);
		}
	}
	if (Record::liveCount () != liveBefore  ||  tempDirs () != tempsBefore)
		return fail ("forecast cases leaked");
	printf ("FORECAST ok\n");
	fflush (stdout);
	return 0;
} // forecastCases

static int peekCases (char const * const dir)
{
	char path [512];
	std::string z (600, 'z');
	snprintf (path, sizeof path, "%s/filter.tsv", dir);
	writeTextFile (path, std::string ("k\tv\nno\ts\nyes\t") + z + "\n");
	int const liveBefore = Record::liveCount ();
	{
		Plan * scan = new ScanPlan (path);
		Plan * filter = new FilterPlan (scan, 0, EQ, "yes");
		Iterator * it = filter->init ();
		InputPeek const small = it->peekNext (160);
		int const liveSmall = Record::liveCount ();
		if (small.kind != InputPeekNeedRoom  ||  liveSmall != liveBefore)
		{
			delete it;
			delete filter;
			return fail ("filter peek retained the long row");
		}
		InputPeek const again = it->peekNext (160);
		if (again.kind != InputPeekNeedRoom  ||  Record::liveCount () != liveBefore)
		{
			delete it;
			delete filter;
			return fail ("repeated small peek changed the filter");
		}
		InputPeek const wide = it->peekNext (~(uint64_t) 0);
		if (wide.kind != InputPeekKnown  ||  wide.bytes <= 160)
		{
			delete it;
			delete filter;
			return fail ("wide peek did not report the passing row");
		}
		uint64_t const exact = wide.bytes;
		Record * row = it->next ();
		if (row == NULL  ||  (uint64_t) row->accountedBytes () != exact)
		{
			delete row;
			delete it;
			delete filter;
			return fail ("peek then next disagreed");
		}
		delete row;
		Record * extra = it->next ();
		if (extra != NULL)
		{
			delete extra;
			delete it;
			delete filter;
			return fail ("filter duplicated the passing row");
		}
		delete it;
		delete filter;
		if (Record::liveCount () != liveBefore)
			return fail ("filter peek leaked");
	}
	{
		Plan * filter = new FilterPlan (new ScanPlan (path), 0, EQ, "yes");
		Iterator * it = filter->init ();
		InputPeek const zero = it->peekNext (0);
		if (zero.kind != InputPeekNeedRoom  ||  Record::liveCount () != liveBefore)
		{
			delete it;
			delete filter;
			return fail ("filter room 0 retained a row");
		}
		delete it;
		delete filter;
		if (Record::liveCount () != liveBefore)
			return fail ("filter early delete leaked");
	}
	{
		Plan * filter = new FilterPlan (new ScanPlan (path), 0, EQ, "yes");
		Iterator * it = filter->init ();
		InputPeek const wide = it->peekNext (~(uint64_t) 0);
		if (wide.kind != InputPeekKnown  ||  wide.bytes == 0)
		{
			delete it;
			delete filter;
			return fail ("filter size probe failed");
		}
		uint64_t const exact = wide.bytes;
		delete it;
		delete filter;
		if (Record::liveCount () != liveBefore)
			return fail ("deleting a held filter row leaked");
		filter = new FilterPlan (new ScanPlan (path), 0, EQ, "yes");
		it = filter->init ();
		InputPeek const narrow = it->peekNext (exact - 1);
		if (narrow.kind != InputPeekNeedRoom  ||  Record::liveCount () != liveBefore)
		{
			delete it;
			delete filter;
			return fail ("filter room one byte short retained the row");
		}
		delete it;
		delete filter;
		filter = new FilterPlan (new ScanPlan (path), 0, EQ, "yes");
		it = filter->init ();
		InputPeek const fit = it->peekNext (exact);
		if (fit.kind != InputPeekKnown  ||  fit.bytes != exact)
		{
			delete it;
			delete filter;
			return fail ("filter exact room rejected the row");
		}
		Record * row = it->next ();
		delete row;
		Record * end = it->next ();
		if (row == NULL  ||  end != NULL)
		{
			delete end;
			delete it;
			delete filter;
			return fail ("filter exact peek then next disagreed");
		}
		delete it;
		delete filter;
	}
	{
		Plan * scan = new ScanPlan (path);
		WitnessPlan * witness = new WitnessPlan (new FilterPlan (scan, 0, EQ, "yes"));
		Iterator * it = witness->init ();
		WitnessIterator * const wrapped = dynamic_cast <WitnessIterator *> (it);
		it->peekNext (160);
		if (wrapped == NULL  ||  wrapped->sortVerified ()  ||  witness->sortVerified ())
		{
			delete it;
			delete witness;
			return fail ("peek marked the witness verified");
		}
		it->peekNext (~(uint64_t) 0);
		if (wrapped->sortVerified ()  ||  witness->sortVerified ())
		{
			delete it;
			delete witness;
			return fail ("sized peek marked the witness verified");
		}
		Record * row = it->next ();
		delete row;
		Record * end = it->next ();
		delete end;
		if (end != NULL  ||  ! wrapped->sortVerified ())
		{
			delete it;
			delete witness;
			return fail ("witness did not verify after a real EOF");
		}
		delete it;
		delete witness;
	}
	{
		snprintf (path, sizeof path, "%s/opaque.tsv", dir);
		writeTextFile (path, "k\tv\nyes\tok\n");
		Plan * filter = new FilterPlan (new OpaquePlan (new ScanPlan (path)), 0, EQ, "yes");
		Iterator * it = filter->init ();
		InputPeek const peek = it->peekNext (1000);
		delete it;
		delete filter;
		if (peek.kind != InputPeekUnknown)
			return fail ("hint-less filter became a hard error");
	}
	{
		snprintf (path, sizeof path, "%s/bad.tsv", dir);
		writeTextFile (path, "k\tv\nno\ts\nbadline\n");
		Plan * filter = new FilterPlan (new ScanPlan (path), 0, EQ, "yes");
		Iterator * it = filter->init ();
		bool threw = false;
		try
		{
			it->peekNext (1000);
		}
		catch (PlanError const &)
		{
			threw = true;
		}
		delete it;
		delete filter;
		if ( ! threw  ||  Record::liveCount () != liveBefore)
			return fail ("filter peek exception leaked");
	}
	snprintf (path, sizeof path, "%s/left.tsv", dir);
	writeTextFile (path, "k\tv\nk\tL\n");
	char rightPath [512];
	snprintf (rightPath, sizeof rightPath, "%s/right.tsv", dir);
	writeTextFile (rightPath, "k\tv\nk\tR\n");
	{
		std::vector<int> key (1, 0);
		Plan * join = new MergeJoinPlan (new ScanPlan (path), new ScanPlan (rightPath),
				key, key, INNER);
		Iterator * it = join->init ();
		int const before = Record::liveCount ();
		InputPeek const tiny = it->peekNext (1);
		int const after = Record::liveCount ();
		if (tiny.kind != InputPeekNeedRoom  ||  after > before + 2)
		{
			fprintf (stderr, "join peek kind=%d before=%d after=%d bytes=%llu\n",
					(int) tiny.kind, before, after,
					(unsigned long long) tiny.bytes);
			delete it;
			delete join;
			return fail ("join peek built the output before checking room");
		}
		InputPeek const wide = it->peekNext (~(uint64_t) 0);
		if (wide.kind != InputPeekKnown  ||  wide.bytes <= 1)
		{
			delete it;
			delete join;
			return fail ("join wide peek missed the output");
		}
		Record * row = it->next ();
		if (row == NULL)
		{
			delete it;
			delete join;
			return fail ("join dropped the peeked row");
		}
		delete row;
		Record * end = it->next ();
		if (end != NULL)
		{
			delete end;
			delete it;
			delete join;
			return fail ("join duplicated the peeked row");
		}
		delete it;
		delete join;
		if (Record::liveCount () != liveBefore)
			return fail ("join peek leaked");
	}
	{
		std::vector<int> key (1, 0);
		Plan * join = new MergeJoinPlan (new ScanPlan (path), new ScanPlan (rightPath),
				key, key, INNER);
		Iterator * it = join->init ();
		int const before = Record::liveCount ();
		InputPeek const zero = it->peekNext (0);
		if (zero.kind != InputPeekNeedRoom  ||  Record::liveCount () > before + 2)
		{
			delete it;
			delete join;
			return fail ("join room 0 built an output");
		}
		delete it;
		delete join;
		if (Record::liveCount () != liveBefore)
			return fail ("join early delete leaked");
		join = new MergeJoinPlan (new ScanPlan (path), new ScanPlan (rightPath),
				key, key, INNER);
		it = join->init ();
		InputPeek const wide = it->peekNext (~(uint64_t) 0);
		if (wide.kind != InputPeekKnown  ||  wide.bytes <= 1)
		{
			delete it;
			delete join;
			return fail ("join size probe failed");
		}
		uint64_t const exact = wide.bytes;
		delete it;
		delete join;
		join = new MergeJoinPlan (new ScanPlan (path), new ScanPlan (rightPath),
				key, key, INNER);
		it = join->init ();
		int const base = Record::liveCount ();
		InputPeek const narrow = it->peekNext (exact - 1);
		if (narrow.kind != InputPeekNeedRoom  ||  Record::liveCount () > base + 2)
		{
			delete it;
			delete join;
			return fail ("join room one byte short built the output");
		}
		delete it;
		delete join;
		join = new MergeJoinPlan (new ScanPlan (path), new ScanPlan (rightPath),
				key, key, INNER);
		it = join->init ();
		InputPeek const fit = it->peekNext (exact);
		if (fit.kind != InputPeekKnown  ||  fit.bytes != exact)
		{
			delete it;
			delete join;
			return fail ("join exact room rejected the output");
		}
		Record * row = it->next ();
		delete row;
		Record * end = it->next ();
		if (row == NULL  ||  end != NULL)
		{
			delete end;
			delete it;
			delete join;
			return fail ("join exact peek then next disagreed");
		}
		delete it;
		delete join;
		if (Record::liveCount () != liveBefore)
			return fail ("join exact peek leaked");
	}
	printf ("PEEK ok\n");
	fflush (stdout);
	return 0;
} // peekCases

static int allocOwnerCase (char const * const kind, char const * const left,
		char const * const right)
{
	int const liveBefore = Record::liveCount ();
	int const joinsBefore = MergeJoinIterator::liveCount ();
	int const sortsBefore = SortIterator::liveCount ();
	allocStart ();
	Plan * plan = NULL;
	Iterator * it = NULL;
	try
	{
		std::vector<int> key (1, 0);
		if (strcmp (kind, "scan-sort") == 0)
			plan = new SortPlan (new ScanPlan (left), key);
		else if (strcmp (kind, "filter-sort") == 0)
			plan = new SortPlan (new FilterPlan (new ScanPlan (left), 0, EQ, "a"), key);
		else if (strcmp (kind, "join-sort") == 0)
			plan = new SortPlan (new MergeJoinPlan (new ScanPlan (left),
					new ScanPlan (right), key, key, INNER), key);
		else if (strcmp (kind, "sort-join") == 0)
			plan = new MergeJoinPlan (new SortPlan (new ScanPlan (left), key),
					new SortPlan (new ScanPlan (right), key), key, key, INNER);
		else if (strcmp (kind, "nested") == 0)
			plan = new SortPlan (new MergeJoinPlan (
					new SortPlan (new ScanPlan (left), key),
					new SortPlan (new ScanPlan (right), key),
					key, key, INNER), key);
		else
			return fail ("unknown owner kind");
		it = plan->init ();
		bool const sorting = strcmp (kind, "sort-join") != 0;
		if ( ! sorting)
		{
			for (;;)
			{
				Record * const row = it->next ();
				if (row == NULL)
					break;
				delete row;
			}
		}
		SortIterator * const sort = dynamic_cast <SortIterator *> (it);
		MergeJoinIterator * const join = dynamic_cast <MergeJoinIterator *> (it);
		unsigned long long ledger = 0;
		unsigned long long measured = 0;
		if (sorting)
		{
			if (sort == NULL)
				throw PlanError ("sort iterator missing");
			ledger = (unsigned long long) sort->peakAccountedBytes ();
			measured = sortOwnerPeak (sort);
		}
		else
		{
			if (join == NULL)
				throw PlanError ("join iterator missing");
			ledger = (unsigned long long) join->accountedPeak ();
			measured = joinAllocPeak ();
		}
		unsigned long long const joinLive = joinAllocLive ();
		unsigned long long const other = otherOwnerLive (sorting ? (void *) sort : NULL);
		int const joins = MergeJoinIterator::liveCount () - joinsBefore;
		int const sorts = SortIterator::liveCount () - sortsBefore;
		printf ("OWNER kind=%s ledger=%llu measured=%llu join_live=%llu "
				"other_live=%llu joins=%d sorts=%d tracked=%d\n",
				kind, ledger, measured, joinLive, other, joins, sorts,
				allocTracked ());
		fflush (stdout);
		delete it;
		it = NULL;
		delete plan;
		plan = NULL;
		if (Record::liveCount () != liveBefore)
			return fail ("owner case leaked");
		return 0;
	}
	catch (PlanError const & error)
	{
		delete it;
		delete plan;
		return fail (error.message ());
	}
} // allocOwnerCase

static void putFixedKey (Record * const row, unsigned long const value)
{
	byte * const data = row->fixedData ();
	data [0] = (byte) ((value >> 24) & 255);
	data [1] = (byte) ((value >> 16) & 255);
	data [2] = (byte) ((value >> 8) & 255);
	data [3] = (byte) (value & 255);
} // putFixedKey

static unsigned long fixedKey (Record const * const row)
{
	byte const * const data = row->fixedBytes ();
	return ((unsigned long) data [0] << 24)
			| ((unsigned long) data [1] << 16)
			| ((unsigned long) data [2] << 8)
			| (unsigned long) data [3];
} // fixedKey

// Sorts only the first n caller-owned pointers. The suffix is not part of
// the sort range. This is the same sortRows entry spillPrefix uses.
static int prefixSort (char const * const kind, char const * const nText,
		char const * const suffixText, char const * const adaptiveText)
{
	unsigned long const n = strtoul (nText, NULL, 10);
	unsigned long const suffix = strtoul (suffixText, NULL, 10);
	if (n > 100000  ||  suffix > 100000)
		return fail ("prefix range is too large");
	bool const ascending = strcmp (kind, "ascending") == 0;
	bool const equal = strcmp (kind, "equal") == 0;
	bool const strict = strcmp (kind, "strict-descending") == 0;
	bool const mixed = strcmp (kind, "mixed") == 0;
	if ( ! ascending  &&  ! equal  &&  ! strict  &&  ! mixed)
		return fail ("unknown prefix kind");
	bool adaptive = true;
	if (strcmp (adaptiveText, "on") == 0)
		adaptive = true;
	else if (strcmp (adaptiveText, "off") == 0)
		adaptive = false;
	else
		return fail ("adaptive must be on or off");

	int const liveBefore = Record::liveCount ();
	int const tempsBefore = tempDirs ();
	std::vector<Record *> rows;
	std::vector<Record *> prefixBefore;
	std::vector<unsigned long> suffixKeys;
	Plan * plan = NULL;
	Iterator * it = NULL;
	try
	{
		rows.reserve ((size_t) n + (size_t) suffix);
		for (unsigned long i = 0;  i < n;  ++ i)
		{
			Record * const row = new Record ((RowSize) 4);
			unsigned long key = i;
			if (equal)
				key = 0;
			else if (strict)
				key = n - i;
			else if (mixed)
				key = i ^ 1UL;
			putFixedKey (row, key);
			rows.push_back (row);
		}
		for (unsigned long i = 0;  i < suffix;  ++ i)
		{
			Record * const row = new Record ((RowSize) 4);
			putFixedKey (row, 0x80000000UL + i);
			rows.push_back (row);
			suffixKeys.push_back (fixedKey (row));
		}
		prefixBefore.assign (rows.begin (), rows.begin () + (size_t) n);

		plan = adaptPlan (new SortPlan (new ScanPlan (0, (RowSize) 4, NULL)), adaptive);
		it = plan->init ();
		SortIterator * const sort = dynamic_cast <SortIterator *> (it);
		if (sort == NULL)
			throw PlanError ("sort iterator missing");
		exerciseSortRange (* sort, rows, (size_t) n);

		bool order = true;
		for (size_t i = 1;  i < (size_t) n;  ++ i)
			if (fixedKey (rows [i - 1]) > fixedKey (rows [i]))
				order = false;
		bool permutation = prefixBefore.size () == (size_t) n;
		if (permutation)
		{
			std::vector<unsigned long> before;
			std::vector<unsigned long> after;
			before.reserve (prefixBefore.size ());
			after.reserve (prefixBefore.size ());
			for (size_t i = 0;  i < prefixBefore.size ();  ++ i)
			{
				before.push_back (fixedKey (prefixBefore [i]));
				after.push_back (fixedKey (rows [i]));
			}
			std::sort (before.begin (), before.end ());
			std::sort (after.begin (), after.end ());
			permutation = before == after;
		}
		bool identity = true;
		if (ascending  ||  equal)
		{
			for (size_t i = 0;  i < prefixBefore.size ();  ++ i)
				if (rows [i] != prefixBefore [i])
					identity = false;
		}
		else if (strict)
		{
			for (size_t i = 0;  i < prefixBefore.size ();  ++ i)
				if (rows [i] != prefixBefore [prefixBefore.size () - 1 - i])
					identity = false;
		}
		else
		{
			identity = true;
			for (size_t i = 0;  i < prefixBefore.size ();  ++ i)
				if (rows [i] != prefixBefore [i])
					identity = false;
		}
		bool suffixOk = true;
		for (unsigned long i = 0;  i < suffix;  ++ i)
		{
			size_t const index = (size_t) n + (size_t) i;
			if (rows [index] == NULL  ||  fixedKey (rows [index]) != suffixKeys [(size_t) i])
				suffixOk = false;
		}
		printf ("PREFIX comparisons=%llu detect=%llu boundary=%llu "
				"batch_ascending=%llu batch_strict_descending=%llu skipped_merges=%llu "
				"peak=%llu order=%d permutation=%d identity=%d suffix=%d\n",
				(unsigned long long) sort->comparisonCount (),
				(unsigned long long) sort->adaptiveDetectComparisons (),
				(unsigned long long) sort->adaptiveBoundaryComparisons (),
				(unsigned long long) sort->batchAscendingCount (),
				(unsigned long long) sort->batchStrictDescendingCount (),
				(unsigned long long) sort->skippedMergeCount (),
				(unsigned long long) sort->peakAccountedBytes (),
				order ? 1 : 0, permutation ? 1 : 0, identity ? 1 : 0,
				suffixOk ? 1 : 0);
		fflush (stdout);
		for (size_t i = 0;  i < rows.size ();  ++ i)
		{
			delete rows [i];
			rows [i] = NULL;
		}
		rows.clear ();
		delete it;
		it = NULL;
		delete plan;
		plan = NULL;
		bool const identityRequired = ascending  ||  equal  ||  strict;
		if ( ! order  ||  ! permutation  ||  ! suffixOk
				||  (identityRequired  &&  ! identity)
				||  (mixed  &&  n >= 2  &&  identity))
			return fail ("prefix range changed");
		if (Record::liveCount () != liveBefore  ||  tempDirs () != tempsBefore)
			return fail ("cleanup failed");
		return 0;
	}
	catch (PlanError const & error)
	{
		for (size_t i = 0;  i < rows.size ();  ++ i)
			delete rows [i];
		delete it;
		delete plan;
		return fail (error.message ());
	}
	catch (...)
	{
		for (size_t i = 0;  i < rows.size ();  ++ i)
			delete rows [i];
		delete it;
		delete plan;
		return fail ("prefix sort failed");
	}
} // prefixSort

static int adaptiveIsolation ()
{
	char const * const descending = "/tmp/cs764-adaptive-desc.txt";
	char const * const equal = "/tmp/cs764-adaptive-equal.txt";
	FILE * file = fopen (descending, "w");
	if (file == NULL)
		return fail ("cannot write isolation input");
	fputs ("d\nc\nb\na\n", file);
	fclose (file);
	file = fopen (equal, "w");
	if (file == NULL)
		return fail ("cannot write isolation input");
	fputs ("a\na\na\na\n", file);
	fclose (file);

	int const liveBefore = Record::liveCount ();
	int const tempsBefore = tempDirs ();
	SortPlan * onPlan = NULL;
	SortPlan * offPlan = NULL;
	Iterator * onIt = NULL;
	Iterator * offIt = NULL;
	try
	{
		onPlan = adaptPlan (new SortPlan (new ScanPlan (4, (RowSize) 1, descending)), true);
		offPlan = adaptPlan (new SortPlan (new ScanPlan (4, (RowSize) 1, descending)), false);
		onIt = onPlan->init ();
		offIt = offPlan->init ();
		SortIterator * const onSort = dynamic_cast <SortIterator *> (onIt);
		SortIterator * const offSort = dynamic_cast <SortIterator *> (offIt);
		if (onSort == NULL  ||  offSort == NULL)
			throw PlanError ("sort iterator missing");
		bool ok = onPlan->adaptiveEnabled ()  &&  ! offPlan->adaptiveEnabled ()
				&& onSort->comparisonCount () == 3
				&& offSort->comparisonCount () == 4
				&& onSort->batchStrictDescendingCount () == 1
				&& offSort->batchStrictDescendingCount () == 0
				&& onSort->adaptiveDetectComparisons () == 3
				&& offSort->adaptiveDetectComparisons () == 0;
		uint64_t const onCount = onSort->comparisonCount ();
		offPlan->setAdaptiveEnabled (true);
		ok = ok && onPlan->adaptiveEnabled ()
				&& offSort->comparisonCount () == 4
				&& onSort->comparisonCount () == onCount;
		delete offIt;
		offIt = NULL;
		offIt = offPlan->init ();
		SortIterator * const again = dynamic_cast <SortIterator *> (offIt);
		ok = ok && again != NULL
				&& again->comparisonCount () == 3
				&& again != onSort
				&& onSort->comparisonCount () == onCount
				&& onSort->batchStrictDescendingCount () == 1
				&& again->adaptiveDetectComparisons () == 3
				&& onSort->adaptiveDetectComparisons () == 3;
		delete onIt;
		onIt = NULL;
		delete offIt;
		offIt = NULL;
		delete onPlan;
		onPlan = NULL;
		delete offPlan;
		offPlan = NULL;

		onPlan = adaptPlan (new SortPlan (new ScanPlan (4, (RowSize) 1, equal)), true);
		offPlan = adaptPlan (new SortPlan (new ScanPlan (4, (RowSize) 1, equal)), false);
		onIt = onPlan->init ();
		offIt = offPlan->init ();
		SortIterator * const onEqual = dynamic_cast <SortIterator *> (onIt);
		SortIterator * const offEqual = dynamic_cast <SortIterator *> (offIt);
		ok = ok && onEqual != NULL && offEqual != NULL
				&& onEqual->comparisonCount () == 3
				&& offEqual->comparisonCount () == 4
				&& onEqual->batchAscendingCount () == 1
				&& offEqual->batchAscendingCount () == 0;
		delete onIt;
		onIt = NULL;
		delete offIt;
		offIt = NULL;
		delete onPlan;
		onPlan = NULL;
		delete offPlan;
		offPlan = NULL;
		remove (descending);
		remove (equal);
		if (Record::liveCount () != liveBefore  ||  tempDirs () != tempsBefore)
			return fail ("cleanup failed");
		if ( ! ok)
			return fail ("adaptive state leaked between plans");
		printf ("ISOLATION ok=1\n");
		fflush (stdout);
		return 0;
	}
	catch (PlanError const & error)
	{
		delete onIt;
		delete offIt;
		delete onPlan;
		delete offPlan;
		remove (descending);
		remove (equal);
		return fail (error.message ());
	}
} // adaptiveIsolation

#ifdef CS764_READ_AHEAD_TEST
#include "tests/read_ahead_probe.h"
#endif
#ifdef CS764_OVC_TEST
#include "tests/ovc_probe.h"
#endif

#ifdef CS764_HASH_JOIN_TEST
#include "tests/hash_join_probe.h"
#endif

#ifdef CS764_STORAGE_TIERS_TEST
#include "tests/storage_tiers_probe.h"
#endif

int main (int argc, char * argv [])
{
	try
	{
#ifdef CS764_READ_AHEAD_TEST
        if (argc == 4 && strcmp (argv[1], "ra-probe") == 0)
            return readAheadProbe (argv[2], argv[3]);
#endif
#ifdef CS764_OVC_TEST
        if(argc==4 && strcmp(argv[1],"ovc-probe")==0) return ovcProbe(argv[2],argv[3]);
#endif
#ifdef CS764_HASH_JOIN_TEST
        if(argc>=3 && strcmp(argv[1],"hash-probe")==0) return hashProbe(argc,argv);
#endif
#ifdef CS764_STORAGE_TIERS_TEST
        if(argc==6 && strcmp(argv[1],"tier-probe")==0) return storageTierProbe(argv[2],argv[3],argv[4],argv[5]);
#endif
		if (argc < 2)
			return fail ("missing mode");
		{
			int const filterStatus = filterCommand (argc, argv);
			if (filterStatus >= 0)
				return filterStatus;
		}
		if (strcmp (argv [1], "probe") == 0)
			return probe ();
		if (strcmp (argv [1], "roundtrip") == 0)
			return roundTrip ();
		if (strcmp (argv [1], "corrupt") == 0)
			return corrupt ();
		if (strcmp (argv [1], "prefix-sort") == 0  &&  argc == 6)
			return prefixSort (argv [2], argv [3], argv [4], argv [5]);
		if (strcmp (argv [1], "adaptive-isolation") == 0  &&  argc == 2)
			return adaptiveIsolation ();
		{
			bool adaptive = true;
			bool cacheRuns = true;
            bool readAhead = false;
            bool ovc=false, control=false;
            StorageTierOptions tiers;
			if (strcmp (argv [1], "sort-fixed") == 0)
			{
				if (argc < 6)
					return fail ("sort-fixed requires size");
				if ( ! commandSortOptions (argc, argv, 6, adaptive, cacheRuns, readAhead, ovc, control, tiers))
					return fail ("bad sort options");
				return sortFixed (argv [2], argv [3],
						strtoul (argv [4], NULL, 10),
						(unsigned) strtoul (argv [5], NULL, 10), false, adaptive,
						cacheRuns, readAhead, ovc, control, &tiers);
			}
			if (strcmp (argv [1], "witness-fixed") == 0)
			{
				if (argc < 6)
					return fail ("witness-fixed requires size");
				if ( ! commandSortOptions (argc, argv, 6, adaptive, cacheRuns, readAhead, ovc, control, tiers))
					return fail ("bad sort options");
				return sortFixed (argv [2], argv [3],
						strtoul (argv [4], NULL, 10),
						(unsigned) strtoul (argv [5], NULL, 10), true, adaptive,
						cacheRuns, readAhead, ovc, control, &tiers);
			}
			if (strcmp (argv [1], "sort-tsv") == 0)
			{
				if (argc < 5)
					return fail ("sort-tsv requires keys");
				if ( ! commandSortOptions (argc, argv, 5, adaptive, cacheRuns, readAhead, ovc, control, tiers))
					return fail ("bad sort options");
				return sortTsv (argv [2], argv [3], argv [4], TsvSort, false, false,
						ALL_ROWS, adaptive, cacheRuns, readAhead, ovc, control, &tiers);
			}
			if (strcmp (argv [1], "sort-tsv-alloc") == 0)
			{
				if (argc < 5)
					return fail ("sort-tsv-alloc requires keys");
				if ( ! commandSortOptions (argc, argv, 5, adaptive, cacheRuns, readAhead, ovc, control, tiers))
					return fail ("bad sort options");
				return sortTsv (argv [2], argv [3], argv [4], TsvSort, false, true,
						ALL_ROWS, adaptive, cacheRuns, readAhead, ovc, control, &tiers);
			}
			if (strcmp (argv [1], "witness-tsv") == 0)
			{
				if (argc < 5)
					return fail ("witness-tsv requires keys");
				if ( ! commandSortOptions (argc, argv, 5, adaptive, cacheRuns, readAhead, ovc, control, tiers))
					return fail ("bad sort options");
				return sortTsv (argv [2], argv [3], argv [4], TsvSort, true, false,
						ALL_ROWS, adaptive, cacheRuns, readAhead, ovc, control, &tiers);
			}
			if (strcmp (argv [1], "sort-distinct") == 0)
			{
				if (argc < 5)
					return fail ("sort-distinct requires keys");
				if ( ! commandSortOptions (argc, argv, 5, adaptive, cacheRuns, readAhead, ovc, control, tiers))
					return fail ("bad sort options");
				return sortTsv (argv [2], argv [3], argv [4], TsvDistinct, true, false,
						ALL_ROWS, adaptive, cacheRuns, readAhead, ovc, control, &tiers);
			}
			if (strcmp (argv [1], "sort-distinct-alloc") == 0)
			{
				if (argc < 5)
					return fail ("sort-distinct-alloc requires keys");
				if ( ! commandSortOptions (argc, argv, 5, adaptive, cacheRuns, readAhead, ovc, control, tiers))
					return fail ("bad sort options");
				return sortTsv (argv [2], argv [3], argv [4], TsvDistinct, false, true,
						ALL_ROWS, adaptive, cacheRuns, readAhead, ovc, control, &tiers);
			}
			if (strcmp (argv [1], "instream-distinct") == 0)
			{
				if (argc < 5)
					return fail ("instream-distinct requires keys");
				if ( ! commandSortOptions (argc, argv, 5, adaptive, cacheRuns, readAhead, ovc, control, tiers))
					return fail ("bad sort options");
				return sortTsv (argv [2], argv [3], argv [4], TsvInStream, true, false,
						ALL_ROWS, adaptive, cacheRuns, readAhead, ovc, control, &tiers);
			}
		}
		{
			bool adaptive = true;
			bool cacheRuns = true;
            bool readAhead = false;
            bool ovc=false, control=false;
            StorageTierOptions tiers;
			if (strcmp (argv [1], "sort-count") == 0
					||  strcmp (argv [1], "sort-count-alloc") == 0
					||  strcmp (argv [1], "instream-count") == 0)
			{
				if (argc < 6)
					return fail ("sort-count requires counted column");
				if ( ! commandSortOptions (argc, argv, 6, adaptive, cacheRuns, readAhead, ovc, control, tiers))
					return fail ("bad sort options");
				int counted = ALL_ROWS;
				if (strcmp (argv [5], "*") != 0)
					counted = (int) strtol (argv [5], NULL, 10);
				bool const alloc = strcmp (argv [1], "sort-count-alloc") == 0;
				bool const stream = strcmp (argv [1], "instream-count") == 0;
				TsvQuery const query = stream ? TsvInCount : TsvCount;
				return sortTsv (argv [2], argv [3], argv [4], query, ! alloc, alloc,
						counted, adaptive, cacheRuns, readAhead, ovc, control, &tiers);
			}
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
		if ((strcmp (argv [1], "set-tsv") == 0
				||  strcmp (argv [1], "set-tsv-alloc") == 0)
				&&  (argc == 6  ||  argc == 9))
		{
			int const op = parseSet (argv [5]);
			if (op < 0)
				return fail ("unknown set operation");
			bool sorted = false;
			unsigned limit = 0;
			char const * opaque = NULL;
			if (argc == 9)
			{
				sorted = strcmp (argv [6], "sort") == 0;
				if (strcmp (argv [7], "all") != 0)
					limit = (unsigned) strtoul (argv [7], NULL, 10);
				opaque = argv [8];
			}
			// Sort the whole row. A set is not ordered on the first column only.
			std::string keyText = "0";
			if (sorted)
			{
				ScanPlan const probe (argv [2]);
				int const columns = probe.columnCount ();
				if (columns < 0)
					return fail ("set schema is unknown");
				keyText.clear ();
				for (int i = 0;  i < columns;  ++ i)
				{
					if (i != 0)
						keyText.push_back (',');
					keyText += std::to_string (i);
				}
			}
			return joinTsv (argv [2], argv [3], argv [4],
					keyText.c_str (), keyText.c_str (),
					sorted, strcmp (argv [1], "set-tsv-alloc") == 0,
					limit, 0, 0, false, false, opaque, INNER,
					0, false, 0, NULL, 0, op);
		}
		if (strcmp (argv [1], "set-fault") == 0  &&  argc == 7)
		{
			int fault = 0;
			if (strcmp (argv [5], "drop") == 0)
				fault = 1;
			else if (strcmp (argv [5], "dup") == 0)
				fault = 2;
			else if (strcmp (argv [5], "mutate") == 0)
				fault = 3;
			else if (strcmp (argv [5], "null") == 0)
				fault = 4;
			else if (strcmp (argv [5], "first") == 0)
				fault = 5;
			else if (strcmp (argv [5], "preskip") == 0)
				fault = 9;
			else if (strcmp (argv [5], "droptail") == 0)
				fault = 14;
			else if (strcmp (argv [5], "union2") == 0)
				fault = 20;
			else if (strcmp (argv [5], "dropright") == 0)
				fault = 21;
			else if (strcmp (argv [5], "multi") == 0)
				fault = 22;
			else if (strcmp (argv [5], "subtract") == 0)
				fault = 24;
			else if (strcmp (argv [5], "swapdiff") == 0)
				fault = 25;
			else if (strcmp (argv [5], "keepdup") == 0)
				fault = 26;
			else if (strcmp (argv [5], "disorder") == 0)
				fault = 27;
			else if (strcmp (argv [5], "cross") == 0)
				fault = 28;
			else if (strcmp (argv [5], "preseal") == 0)
				fault = 29;
			else if (strcmp (argv [5], "blindleft") == 0)
				fault = 30;
			else
				return fail ("unknown set fault");
			int const op = parseSet (argv [6]);
			if (op < 0)
				return fail ("unknown set operation");
			return joinTsv (argv [2], argv [3], argv [4], "0", "0",
					false, false, 0, fault, 0, false, false, NULL, INNER,
					0, false, 0, NULL, 0, op);
		}
		if (strcmp (argv [1], "set-child-fail") == 0  &&  argc == 8)
		{
			int side = 0;
			if (strcmp (argv [5], "left") == 0)
				side = 1;
			else if (strcmp (argv [5], "right") == 0)
				side = 2;
			else
				return fail ("unknown child side");
			bool atInit = false;
			int succeed = 0;
			if (strcmp (argv [6], "init") == 0)
				atInit = true;
			else if (strcmp (argv [6], "next") == 0)
				succeed = 0;
			else if (strcmp (argv [6], "next-after") == 0)
				succeed = 1;
			else
				return fail ("unknown child point");
			int const op = parseSet (argv [7]);
			if (op < 0)
				return fail ("unknown set operation");
			return joinTsv (argv [2], argv [3], argv [4], "0", "0",
					false, false, 0, 0, 0, false, false, NULL, INNER,
					side, atInit, 0, NULL, succeed, op);
		}
		if (strcmp (argv [1], "set-output-fail") == 0  &&  argc == 7)
		{
			int const op = parseSet (argv [5]);
			if (op < 0)
				return fail ("unknown set operation");
			g_outputSkip = atoi (argv [6]);
			return joinTsv (argv [2], argv [3], argv [4], "0", "0",
					false, false, 0, 0, 0, false, true, NULL, INNER,
					0, false, 0, NULL, 0, op);
		}
		if (strcmp (argv [1], "set-downstream") == 0  &&  argc == 8)
		{
			int const op = parseSet (argv [5]);
			if (op < 0)
				return fail ("unknown set operation");
			int downstream = 0;
			if (strcmp (argv [6], "sort") == 0)
				downstream = 1;
			else if (strcmp (argv [6], "count") == 0)
				downstream = 2;
			else
				return fail ("unknown downstream");
			return joinTsv (argv [2], argv [3], argv [4], "0", "0",
					false, true, 0, 0, 0, false, false, NULL, INNER,
					0, false, downstream, argv [7], 0, op);
		}
		if (strcmp (argv [1], "set-exercise") == 0  &&  argc == 5)
		{
			int const op = parseSet (argv [4]);
			if (op < 0)
				return fail ("unknown set operation");
			return setExercise (argv [2], argv [3], op);
		}
		if (strcmp (argv [1], "set-alloc-scan") == 0  &&  argc == 5)
		{
			int const op = parseSet (argv [4]);
			if (op < 0)
				return fail ("unknown set operation");
			return setAllocScan (argv [2], argv [3], op);
		}
		if (strcmp (argv [1], "peek-cases") == 0  &&  argc == 3)
			return peekCases (argv [2]);
		if (strcmp (argv [1], "forecast-cases") == 0  &&  argc == 3)
			return forecastCases (argv [2]);
		if (strcmp (argv [1], "alloc-owner") == 0  &&  argc == 5)
			return allocOwnerCase (argv [2], argv [3], argv [4]);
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
