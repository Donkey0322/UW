#include <dirent.h>
#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <string>

#include "Sort.h"
#include <MemHierarchy.h>
#include "RunStore.h"
#include "StorageTiers.h"
#ifdef CS764_STORAGE_TIERS_TEST
void (*cs764_tier_hook)(int,int,uint64_t,char const *,uint64_t)=NULL;
int cs764_tier_active_reservations=0;
int cs764_tier_live_states=0;
#endif

#ifdef CS764_OVC_TEST
void (*cs764_ovc_test_hook)(int) = NULL;
#endif

// Set by the allocation test before init(). The engine leaves it null.
// Phase 1 is inside the child. Phase 0 is a peek returning: do not adopt.
// A prefetch that peek retained still belongs to the child. Phase 2 is
// next() returning: adopt the record now handed to this sort. Phase 3 is
// a witness's private copy and is not part of this budget.
extern "C" void (* cs764_alloc_phase_hook) (int) = NULL;
extern "C" void (* cs764_push_sort_owner) (void *) = NULL;
extern "C" void (* cs764_pop_sort_owner) () = NULL;
extern "C" void (* cs764_adopt_record) (Record *) = NULL;

// The allocation test arms this so the next temporary-directory assignment
// throws. Production leaves it null. The hook runs before that assignment
// and must not itself create the directory.
extern "C" void (* cs764_before_temp_dir_assign) () = NULL;

static void childAllocPhase (int const phase)
{
	if (cs764_alloc_phase_hook != NULL)
		cs764_alloc_phase_hook (phase);
} // childAllocPhase

// Phase 4 is this object only. The constructor's own allocations run after
// the phase returns to 0, so they stay in the working set.
void * SortIterator::operator new (size_t const bytes)
{
	childAllocPhase (4);
	try
	{
		void * const pointer = ::operator new (bytes);
		childAllocPhase (0);
		return pointer;
	}
	catch (...)
	{
		childAllocPhase (0);
		throw;
	}
} // SortIterator::operator new

void SortIterator::operator delete (void * const pointer) noexcept
{
	::operator delete (pointer);
} // SortIterator::operator delete

struct ChildPhase
{
	explicit ChildPhase (int const leaving) : _leaving (leaving)
	{
		childAllocPhase (1);
	}
	~ChildPhase () { childAllocPhase (_leaving); }
	int _leaving;
}; // struct ChildPhase

struct SortOwnerScope
{
	explicit SortOwnerScope (SortIterator * const self)
	{
		if (cs764_push_sort_owner != NULL)
			cs764_push_sort_owner (self);
	}
	~SortOwnerScope ()
	{
		if (cs764_pop_sort_owner != NULL)
			cs764_pop_sort_owner ();
	}
}; // struct SortOwnerScope

static int g_liveSorts = 0;
static size_t g_loadPointerReallocs = 0;

namespace
{

class IteratorOwner
{
public:
	explicit IteratorOwner (Iterator * const iterator) : _iterator (iterator) {}
	~IteratorOwner () { delete _iterator; }
	Iterator * get () const { return _iterator; }
	void release () { _iterator = NULL; }
private:
	Iterator * _iterator;
}; // class IteratorOwner

} // namespace

// mkdtemp rewrites XXXXXX in place, so the directory string length is the
// length of this template. ensure () assigns that text onto a default string.
static int formatTempDirectory (char * const buf, size_t const n)
{
	return snprintf (buf, n, "/tmp/cs764-exsort-%ld-XXXXXX", (long) getpid ());
} // formatTempDirectory

class TempSpace
{
public:
	TempSpace () : _seq (0), _tier (NULL) {}
	~TempSpace () { removeAll (); }
	std::string const & directory () const { return _tier ? _tier->owned[1] : _dir; }
    void configure(TierStorage *tier) { _tier=tier; }
    TierStorage *tiers() const { return _tier; }
    bool tiered() const { return _tier!=NULL; }
    std::string const &runDirectory(unsigned tier) const { return _tier ? _tier->owned[tier] : _dir; }

	// The directory is created on the first call. Paths of finished runs are
	// not retained: a deleted run's name can be rebuilt from this sequence
	// number, and removeAll () unlinks whatever is still in the directory.
	uint64_t nextSeq ()
	{
		ensure ();
		uint64_t const seq = _seq;
		++ _seq;
		return seq;
	}

	void steal (TempSpace & other)
	{
		removeAll ();
		_dir.swap (other._dir);
		_seq = other._seq;
		_tier = other._tier;
		other._seq = 0;
		other._tier = NULL;
	}

	void removeAll ()
	{
		if (_tier) { _tier->cleanup(false); _tier=NULL; }
		if (! _dir.empty ())
		{
			DIR * const dir = opendir (_dir.c_str ());
			if (dir != NULL)
			{
				while (dirent * ent = readdir (dir))
				{
					if (strcmp (ent->d_name, ".") == 0
							|| strcmp (ent->d_name, "..") == 0)
						continue;
					char path [512];
					int const wrote = snprintf (path, sizeof path, "%s/%s",
							_dir.c_str (), ent->d_name);
					if (wrote > 0  &&  (size_t) wrote < sizeof path)
						unlink (path);
				}
				closedir (dir);
			}
			rmdir (_dir.c_str ());
		}
		_dir.clear ();

		_seq = 0;
	}

private:
	void ensure ()
	{
		if (_tier) { _tier->ensure(); return; }
		if (!_dir.empty()) return;
		char tmpl [256];
		int const wrote = formatTempDirectory (tmpl, sizeof tmpl);
		if (wrote < 0  ||  (size_t) wrote >= sizeof tmpl)
			throw PlanError ("cannot create sort temporary directory");
		if (mkdtemp (tmpl) == NULL)
			throw PlanError ("cannot create sort temporary directory");
		try
		{
			if (cs764_before_temp_dir_assign != NULL)
				cs764_before_temp_dir_assign ();
			_dir = tmpl;
		}
		catch (...)
		{
			rmdir (tmpl);
			throw;
		}

	}

	std::string _dir;
	uint64_t _seq;
	TierStorage *_tier;
}; // class TempSpace
static_assert(sizeof(TempSpace)==sizeof(std::string)+2*sizeof(uint64_t),"off-path temporary state size");

// Creates one temporary directory and drops it. Used to fail the assignment
// after mkdtemp without depending on a full sort spill.
extern "C" void cs764_probe_temp_directory ()
{
	TempSpace temps;
	temps.nextSeq ();
} // cs764_probe_temp_directory

struct Cursor
{
	RunReader * reader;
	Record * row;
	uint64_t order;
	uint64_t rowBytes;
	// A resident leaf has no reader. The replacement row is already charged.
	bool resident;

	Cursor () : reader (NULL), row (NULL), order (0), rowBytes (0), resident (false) {}
}; // struct Cursor

class Batch
{
public:
	~Batch () { clear (); }

	void clear ()
	{
		for (size_t i = 0;  i < rows.size ();  ++ i)
		{
			delete rows [i];
			rows [i] = NULL;
		}
		rows.clear ();
		forgetRows ();
		// clear () does not free the pointer buffer. pointerBytes stays
		// charged until releasePointerBuffer () actually drops that capacity.
	}
	// Drop row metadata after the records are gone. The pointer buffer's
	// charge is separate and survives until that capacity is released.
	void forgetRows ()
	{
		recordBytes = 0;
		minRow = 0;
		maxRow = 0;
		maxKey = 0;
		maxOutput = 0;
		tsvKind = -1;
		any = false;
	}
	void note (uint64_t const bytes, int const kind, uint64_t const key,
			uint64_t const output)
	{
		if ( ! any  ||  bytes < minRow)
			minRow = bytes;
		if ( ! any  ||  bytes > maxRow)
			maxRow = bytes;
		if ( ! any  ||  key > maxKey)
			maxKey = key;
		if ( ! any  ||  output > maxOutput)
			maxOutput = output;
		if (tsvKind < 0)
			tsvKind = kind;
		any = true;
	}

	std::vector<Record *> rows;
	uint64_t recordBytes;
	uint64_t pointerBytes;
	uint64_t order;
	uint64_t minRow;
	uint64_t maxRow;
	uint64_t maxKey;
	uint64_t maxOutput;
	int tsvKind;
	bool any;

	Batch ()
		: recordBytes (0), pointerBytes (0), order (0),
		  minRow (0), maxRow (0), maxKey (0), maxOutput (0),
		  tsvKind (-1), any (false) {}
}; // class Batch

uint64_t addSaturating (uint64_t const left, uint64_t const right, bool & overflow)
{
	if (left > ~(uint64_t) 0 - right)
	{
		overflow = true;
		return ~(uint64_t) 0;
	}
	return left + right;
} // addSaturating

size_t growCap (size_t const cap, size_t const need)
{
	if (cap >= need)
		return cap;
	size_t grown = (cap == 0) ? 1 : cap;
	while (grown < need)
	{
		if (grown > (~(size_t) 0) / 2)
			return need;
		grown *= 2;
	}
	return grown;
} // growCap

uint64_t auxiliaryBytes (size_t const n)
{
	if (n < 2)
		return 0;
	return (uint64_t) n * (uint64_t) sizeof (Record *);
} // auxiliaryBytes

// Winner/loser tree. Leaves sit on a power-of-two base. A negative leaf is
// exhausted and loses without a key comparison. Replay walks one path.
class Tournament
{
public:
	Tournament () : _base (1), _winner (-1) {}

	int winner () const { return _winner; }
	uint64_t capacityBytes () const
	{
		return (uint64_t) _node.capacity () * (uint64_t) sizeof (int);
	}

	// slots is the charged length. The caller has already reserved that charge.
	void prepare (size_t const slots, int const base)
	{
		_node.reserve (slots);
		_node.assign (slots, -1);
		_base = base;
		_winner = -1;
	}

	void clear ()
	{
		std::vector<int> trash;
		_node.swap (trash);
		_base = 1;
		_winner = -1;
	}

	void setLeaf (size_t const index, int const value)
	{
		_node [(size_t) _base + index] = value;
	}

	template <typename Play>
	void rebuild (Play play)
	{
		for (int index = _base - 1;  index >= 1;  -- index)
			_node [(size_t) index] = play (_node [(size_t) index * 2],
					_node [(size_t) index * 2 + 1]);
		_winner = _node [1];
	}

	template <typename Play>
	void replay (size_t const leaf, Play play)
	{
		int index = _base + (int) leaf;
		while (index > 1)
		{
			index /= 2;
			_node [(size_t) index] = play (_node [(size_t) index * 2],
					_node [(size_t) index * 2 + 1]);
		}
		_winner = _node [1];
	}

private:
	std::vector<int> _node;
	int _base;
	int _winner;
};

struct TournamentShape
{
	int base;
	size_t slots;
	uint64_t bytes;
};

TournamentShape tournamentShape (size_t const leaves)
{
	TournamentShape shape;
	shape.base = 1;
	while ((size_t) shape.base < leaves)
	{
		if (shape.base > 0x3fffffff)
			throw PlanError ("minimum merge working set does not fit in MEMORY_SIZE");
		shape.base *= 2;
	}
	if (leaves == 0)
		shape.base = 1;
	shape.slots = (size_t) shape.base * 2;
	shape.bytes = (uint64_t) shape.slots * (uint64_t) sizeof (int);
	return shape;
}
struct SortIterator::SortExternal
{
	TempSpace temps;
	std::vector<Cursor> cursors;
	std::vector<Record *> resident;
	size_t residentPos;
	Tournament tree;
	uint64_t treeBytes;

	SortExternal () : residentPos (0), treeBytes (0) {}

	~SortExternal ()
	{
		for (size_t i = 0;  i < cursors.size ();  ++ i)
		{
			delete cursors [i].row;
			cursors [i].row = NULL;
			delete cursors [i].reader;
			cursors [i].reader = NULL;
		}
		for (size_t i = 0;  i < resident.size ();  ++ i)
		{
			delete resident [i];
			resident [i] = NULL;
		}
	}
}; // SortIterator::SortExternal

SortPlan::SortPlan (Plan * const input)
	: _input (input), _keys (), _outputKeys (), _mode (PLAIN), _counted (ALL_ROWS),
	  _countFault (CountFaultNone), _legacy (true), _defect (SortOk),
	  _adaptive (true), _cacheRuns (true), _readAhead (false), _ovcEnabled (false), _ovcControl (false),
      _storageTiers(false), _ssdLimit(SSD_SIZE), _hddLimit(HDD_SIZE),
	  _finishedComparisons (0), _finishedFieldComparisons (0)
{
	TRACE (false);
} // SortPlan::SortPlan

SortPlan::SortPlan (Plan * const input, std::vector<int> const & keys,
		SortMode const mode, int const counted)
try
	: _input (input), _keys (keys), _outputKeys (), _mode (mode), _counted (counted),
	  _countFault (CountFaultNone), _legacy (false), _defect (SortOk),
	  _adaptive (true), _cacheRuns (true), _readAhead (false), _ovcEnabled (false), _ovcControl (false),
      _storageTiers(false), _ssdLimit(SSD_SIZE), _hddLimit(HDD_SIZE),
	  _finishedComparisons (0), _finishedFieldComparisons (0)
{
	TRACE (false);
	if (_mode != PLAIN  &&  _mode != DISTINCT  &&  _mode != COUNT)
	{
		char message [160];
		snprintf (message, sizeof message, "SortPlan mode %d counted %d is not implemented",
				(int) _mode, _counted);
		throw PlanError (message);
	}
	if (_mode == PLAIN  &&  _keys.empty ())
		throw PlanError ("sort requires at least one key");

	int const columns = _input->columnCount ();
	for (size_t i = 0;  i < _keys.size ();  ++ i)
	{
		if (_keys [i] < 0  ||  (columns >= 0  &&  _keys [i] >= columns))
			throw PlanError ("invalid sort key");
	}
	if (_mode == DISTINCT)
	{
		// Duplicate removal is of the whole row. A key list that skips a
		// column would keep an arbitrary copy of the other fields.
		if (columns < 0)
			throw PlanError ("DISTINCT requires a known column count");
		if ((int) _keys.size () != columns)
			throw PlanError ("DISTINCT requires every column as a key");
		for (int column = 0;  column < columns;  ++ column)
		{
			bool found = false;
			for (size_t i = 0;  i < _keys.size ();  ++ i)
			{
				if (_keys [i] == column)
					found = true;
			}
			if ( ! found)
				throw PlanError ("DISTINCT requires every column as a key");
		}
	}
	if (_mode == COUNT)
	{
		requireCountPlan (_keys, _counted, columns);
		_outputKeys = countOutputKeys (_keys.size ());
	}
}
catch (...)
{
	// The constructor does not finish, so ~SortPlan will not delete input.
	delete input;
	throw;
} // SortPlan::SortPlan

void SortPlan::setStorageTierDirectories(char const *ssd,char const *hdd)
{
    tierRoot(ssd); tierRoot(hdd);
    std::string a(ssd),b(hdd); _ssdRoot.swap(a); _hddRoot.swap(b);
}
void SortPlan::setStorageTierLimits(uint64_t ssd,uint64_t hdd)
{
    if(ssd>(uint64_t)SSD_SIZE || ((uint64_t)HDD_SIZE && (!hdd || hdd>(uint64_t)HDD_SIZE)))
        throw PlanError("runtime storage tier limit exceeds MemHierarchy");
    _ssdLimit=ssd; _hddLimit=hdd;
}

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

int SortPlan::columnCount () const
{
	if (_mode == COUNT)
		return (int) _keys.size () + 1;
	return _input->columnCount ();
} // SortPlan::columnCount

SortIterator::SortIterator (SortPlan const * const plan) :
	_plan (plan),
	_consumed (0), _produced (0), _output (0),
	_comparisons (0), _fieldComparisons (0),
	_runGenComparisons (0), _mergeComparisons (0),
	_adaptiveDetect (0), _adaptiveBoundary (0),
	_batchAscending (0), _batchStrictDescending (0), _skippedMerges (0),
	_adaptiveEnabled (plan != NULL && plan->_adaptive),
	_cacheRunsEnabled (plan != NULL && plan->_cacheRuns),
    _readAheadEnabled (plan != NULL && plan->_readAhead), _streamFailed (false),
    _readAheadFallback (_readAheadEnabled ? "no-disk-run" : "disabled"),
    _readAheadStats (),
    _ovcRequested (plan != NULL && plan->_ovcEnabled),
    _ovcControl (plan != NULL && plan->_ovcControl), _ovc (NULL), _ovcStats (),
    _ovcFallback (_ovcRequested ? "in-memory" : "disabled"), _ovcBytes (0),
	_cacheSplitBatches (0), _cacheSubruns (0),
	_cacheMinSubrunRows (~(uint64_t) 0), _cacheMaxSubrunRows (0),
	_cacheWorksetBound (0), _cacheInterLevels (0),
	_cacheAdaptiveBypass (0), _cacheFallbacks (0),
	_cacheVerifiedBlocks (0), _cacheVerifyComparisons (0),
	_cacheLastBlockWidth (0),
	_cacheLastFallback (0),
	_initialRuns (0), _mergeRounds (0),
	_fanIn (0), _fanInLimit (0), _intermediateFanIn (0),
	_bytesWritten (0), _fwriteBytes (0), _bytesRead (0),
	_choiceSpillRows (0), _choiceKeepRows (0),
	_residentRows (0), _residentBytes (0),
	_initialDiskRows (0), _initialDiskBytes (0),
	_initialMinRows (~(uint64_t) 0), _initialMaxRows (0),
	_initialMinBytes (~(uint64_t) 0), _initialMaxBytes (0),
	_intermediateInRows (0), _intermediateInBytes (0),
	_intermediateOutRows (0), _intermediateOutBytes (0),
	_finalReadBytes (0),
	_manifestRead (0), _manifestWrite (0),
	_runDataRead (0), _runDataWrite (0),
	_distinctComparisons (0), _removed (0), _holdBytes (0),
	_hold (NULL), _emitNext (NULL), _emitCharged (false),
	_distinctFinished (false), _defectUsed (false),
	_observed (false), _observedHash1 (0), _observedHash2 (0),
	_accounted (0), _peakAccounted (0),
    _tiers(NULL), _tiersRequested(plan && plan->_storageTiers),
	_dirAccounted (0), _dirNoted (false),
	_countingMerge (false),
	_residentOrder (0), _residentPointerBytes (0),
	_inputSummary (NULL),
	_external (NULL),
	_countKey (NULL), _countKeyBytes (0),
	_groupComparisons (0), _groupCount (0), _groupRows (0),
	_groupsEmitted (0), 	_countOpen (false), _countEof (false),
	_countFaultUsed (false),
	_loadAccountedCalls (0)
{
	TRACE (false);

	// build () either finishes the members or throws after its own locals
	// have released records and temporary files. g_liveSorts stays unchanged
	// until that succeeds, because a throwing constructor does not run this
	// destructor.
	try
	{
        SortOwnerScope const owned (this);
        if(_tiersRequested) {
            tierRoot(plan->_ssdRoot.c_str()); tierRoot(plan->_hddRoot.c_str());
            uint64_t cost=tierAdd(sizeof(TierStorage),tierAdd(Record::plannedStringHeap(plan->_ssdRoot.size()),Record::plannedStringHeap(plan->_hddRoot.size())));
            requireCharge(cost,"storage tier state does not fit in MEMORY_SIZE");
            _tiers=new TierStorage(plan->_ssdRoot,plan->_hddRoot,plan->_ssdLimit,plan->_hddLimit);
        }
        build ();
	}
	catch (...)
	{
		for (size_t i = 0;  i < _rows.size ();  ++ i)
		{
			delete _rows [i];
			_rows [i] = NULL;
		}
		_rows.clear ();
		delete _ovc;
        _ovc = NULL;
		delete _external;
		_external = NULL;
		for (size_t i = 0;  i < _residentHold.size ();  ++ i)
			delete _residentHold [i];
		_residentHold.clear ();
		delete _inputSummary;
		_inputSummary = NULL;
        delete _tiers; _tiers=NULL;
		throw;
	}
	++ g_liveSorts;
} // SortIterator::SortIterator

SortIterator::~SortIterator ()
{
	TRACE (false);
	-- g_liveSorts;

	// Slots below _produced were handed to the caller, who must delete them.
	// Delete only the records the caller never took. The auxiliary array is
	// already gone and never owned these records.
	for (size_t i = 0;  i < _produced && i < _rows.size ();  ++ i)
		DebugAssert (_rows [i] == NULL);

	for (size_t i = _produced;  i < _rows.size ();  ++ i)
	{
		delete _rows [i];
		_rows [i] = NULL;
	}

	if (_external != NULL)
	{
		for (size_t i = 0;  i < _external->cursors.size ();  ++ i)
			if (_external->cursors [i].reader != NULL)
			{
				_external->cursors [i].reader->stopReadAhead (_readAheadStats);
				if(_tiers) { DiskRun const &r=_tiers->finalRuns[i];
                    _tiers->stats[r.tier].readBytes+=_external->cursors[i].reader->bytesRead(); }
                _finalReadBytes += _external->cursors [i].reader->bytesRead ();
				_runDataRead += _external->cursors [i].reader->bytesRead ();
				_bytesRead += _external->cursors [i].reader->bytesRead ();
			}
		if (_external->treeBytes != 0)
			releaseAccounted (_external->treeBytes);
	}
    delete _ovc;
    _ovc = NULL;
	delete _external;
	_external = NULL;
	if (_hold != NULL)
	{
		releaseAccounted (_holdBytes);
		delete _hold;
		_hold = NULL;
		_holdBytes = 0;
	}
	if (_emitNext != NULL)
	{
		if (_emitCharged)
			releaseAccounted ((uint64_t) _emitNext->accountedBytes ());
		delete _emitNext;
		_emitNext = NULL;
	}
	if (_countKey != NULL)
	{
		releaseAccounted (_countKeyBytes);
		delete _countKey;
		_countKey = NULL;
		_countKeyBytes = 0;
	}

	_plan->_finishedComparisons = _comparisons;
	_plan->_finishedFieldComparisons = _fieldComparisons;
	delete _inputSummary;
	_inputSummary = NULL;

	printStats ();
    delete _tiers; _tiers=NULL;

	traceprintf ("produced %lu of %lu rows\n",
			(unsigned long) (_produced),
			(unsigned long) (_consumed));
} // SortIterator::~SortIterator

namespace
{

template <typename Before>
void heapSiftUp (std::vector<size_t> & heap, size_t pos, Before before)
{
	while (pos > 0)
	{
		size_t const parent = (pos - 1) / 2;
		if ( ! before (heap [pos], heap [parent]))
			break;
		size_t const tmp = heap [pos];
		heap [pos] = heap [parent];
		heap [parent] = tmp;
		pos = parent;
	}
} // heapSiftUp

template <typename Before>
void heapSiftDown (std::vector<size_t> & heap, size_t pos, Before before)
{
	for (;;)
	{
		size_t const left = pos * 2 + 1;
		size_t const right = left + 1;
		size_t best = pos;
		if (left < heap.size ()  &&  before (heap [left], heap [best]))
			best = left;
		if (right < heap.size ()  &&  before (heap [right], heap [best]))
			best = right;
		if (best == pos)
			break;
		size_t const tmp = heap [pos];
		heap [pos] = heap [best];
		heap [best] = tmp;
		pos = best;
	}
} // heapSiftDown

} // namespace


static bool distinctEmitDefect (SortDefect const defect)
{
	return defect == SortDistinctOmit
			||  defect == SortDistinctRepeat
			||  defect == SortDistinctMutate
			||  defect == SortDistinctDisorder;
} // distinctEmitDefect

Record * SortIterator::pullSorted (bool & charged)
{
	TRACE (false);
	charged = false;

	if (_external == NULL)
	{
		if (_produced >= _rows.size ())
			return NULL;

		Record * const row = _rows [_produced];
		_rows [_produced] = NULL;  // caller owns it; do not keep a dangling alias
		++ _produced;
		charged = true;
		return row;
	}

	if (streamWinner () < 0)
		return NULL;

	size_t const best = (size_t) streamWinner ();
	auto const play = [&] (int const left, int const right) -> int
	{
		if (left < 0)
			return right;
		if (right < 0)
			return left;
		Cursor & a = _external->cursors [(size_t) left];
		Cursor & b = _external->cursors [(size_t) right];
		int const cmp = compareRows (* a.row, * b.row);
		if (cmp != 0)
			return cmp < 0 ? left : right;
		if (a.order != b.order)
			return a.order < b.order ? left : right;
		return left < right ? left : right;
	};

	Cursor & chosen = _external->cursors [best];
	Record * const out = chosen.row;
	uint64_t const outBytes = chosen.rowBytes;
	chosen.row = NULL;
	chosen.rowBytes = 0;

	// out stays charged until the replacement record, if any, is charged.
	// Both objects are alive across that allocation. The caller's delete of
	// out happens after this return, which is after the peak has been recorded.
	Record * incoming = NULL;
	bool incomingCharged = false;
	try
	{
		if (chosen.resident)
		{
			while (_external->residentPos < _external->resident.size ()
					&&  _external->resident [_external->residentPos] == NULL)
				++ _external->residentPos;
			if (_external->residentPos < _external->resident.size ())
			{
				incoming = _external->resident [_external->residentPos];
				_external->resident [_external->residentPos] = NULL;
				++ _external->residentPos;
				incomingCharged = true;
			}
		}
        else {
            if(_tiers) TIER_EVENT(11,_tiers->finalRuns[best].tier,_tiers->finalRuns[best].seq,NULL,0);
            incoming=chosen.reader->next();
        }
	}
	catch (...)
	{
		releaseAccounted (outBytes);
		delete out;
		throw;
	}
	if (incoming != NULL)
	{
		uint64_t const bytes = (uint64_t) incoming->accountedBytes ();
		if ( ! incomingCharged  &&  ! charge (bytes))
		{
			delete incoming;
			releaseAccounted (outBytes);
			delete out;
			throw PlanError ("minimum merge working set does not fit in MEMORY_SIZE");
		}
		chosen.row = incoming;
		chosen.rowBytes = bytes;
		if (!_ovc) _external->tree.setLeaf (best, (int) best);
	}
	else
	{
		if (chosen.reader != NULL)
		{
			if(_tiers) {
                try {
                    DiskRun const &run=_tiers->finalRuns[best];
                    _tiers->stats[run.tier].readBytes=tierAdd(_tiers->stats[run.tier].readBytes,chosen.reader->bytesRead());
                } catch(...) { releaseAccounted(outBytes); delete out; throw; }
            }
            _finalReadBytes += chosen.reader->bytesRead ();
			_runDataRead += chosen.reader->bytesRead ();
			_bytesRead += chosen.reader->bytesRead ();
			chosen.reader->stopReadAhead (_readAheadStats);
			delete chosen.reader;
			chosen.reader = NULL;
            releaseAccounted ((uint64_t) sizeof (RunReader) + (uint64_t) HDD_PAGE_SIZE);
            if(_tiers) {
                try { _tiers->erase(_tiers->finalRuns[best]); }
                catch(...) { releaseAccounted(outBytes); delete out; throw; }
            }
		}
		if (!_ovc) _external->tree.setLeaf (best, -1);
	}
    try
    {
        if (_ovc)
        {
            uint64_t c=_ovcStats.comparisons(), f=_ovcStats.fields;
#ifdef CS764_OVC_TEST
            if (cs764_ovc_test_hook) cs764_ovc_test_hook(3);
#endif
            try {
            _ovc->replace((int)best,*out,
                [&](int i) { return _external->cursors[(size_t)i].row; },
                [&](int a,int b) {
                    uint64_t x=_external->cursors[(size_t)a].order, y=_external->cursors[(size_t)b].order;
                    return x!=y?x<y:a<b;
                });
            } catch (...) { syncOvcCounters(c,f); throw; }
            syncOvcCounters(c,f);
        }
        else _external->tree.replay (best, play);
    }
    catch (...)
    {
        releaseAccounted(outBytes); delete out; throw;
    }

	releaseAccounted (outBytes);
	// Count every ordered row, including one DISTINCT later drops.
	// producedCount stays the cursor into the sorted stream. outputCount
	// is the number of rows handed to the caller.
	++ _produced;
	return out;
} // SortIterator::pullSorted

bool SortIterator::sameAsHold (Record const & row)
{
	if (_hold == NULL)
		return false;
	std::vector<int> const * const keys = _plan->_legacy ? NULL : & _plan->_keys;
	return _hold->compareKeys (row, keys, NULL) == 0;
} // SortIterator::sameAsHold

void SortIterator::retainHold (Record const & row)
{
	Record * const copy = row.clone ();
	uint64_t const bytes = (uint64_t) copy->accountedBytes ();
	if ( ! charge (bytes))
	{
		delete copy;
		throw PlanError ("distinct state does not fit in MEMORY_SIZE");
	}
	if (_hold != NULL)
		releaseAccounted (_holdBytes);
	delete _hold;
	_hold = copy;
	_holdBytes = bytes;
} // SortIterator::retainHold

void SortIterator::releaseHold ()
{
	if (_hold == NULL)
		return;
	releaseAccounted (_holdBytes);
	delete _hold;
	_hold = NULL;
	_holdBytes = 0;
} // SortIterator::releaseHold

void SortIterator::finishDistinct ()
{
	if (_distinctFinished)
		return;
	_distinctFinished = true;
	releaseHold ();
	// A throw while a row was still owned leaves the summaries unfinished.
	if (_sortedRun.failed  ||  _distinctRun.failed)
		return;
	_sortedRun.complete = true;
	_distinctRun.complete = true;
} // SortIterator::finishDistinct

void SortIterator::observeOrdered (Record const & row)
{
	// Armed tests throw here, where the encoded-row temporary used to be
	// allocated. The hashes themselves do not allocate.
	Record::failArmedAlloc (Record::AllocFailSummary);
	uint64_t hash1 = 0;
	uint64_t hash2 = 0;
	row.fingerprint (hash1, hash2);
	_sortedRun.sum1 += hash1;
	_sortedRun.sum2 += hash2;
	++ _sortedRun.count;
	// Adjacent uniqueness follows the previous ordered row, not the reducer.
	if ( ! _observed  ||  hash1 != _observedHash1  ||  hash2 != _observedHash2)
	{
		_distinctRun.sum1 += hash1;
		_distinctRun.sum2 += hash2;
		++ _distinctRun.count;
	}
	_observed = true;
	_observedHash1 = hash1;
	_observedHash2 = hash2;
} // SortIterator::observeOrdered

bool SortIterator::reducerDrops (Record const & row, int const fullCmp)
{
	if (_hold == NULL)
		return false;
	if (_plan->_defect == SortDistinctFirstColumn)
	{
		// One column, and only for the rows that are emitted. The summary
		// above has already been updated from the full-row fingerprint.
		std::vector<int> onlyFirst (1, 0);
		++ _distinctComparisons;
		return _hold->compareKeys (row, & onlyFirst, NULL) == 0;
	}
	return fullCmp == 0;
} // SortIterator::reducerDrops

SortIterator::OutputRow::OutputRow (SortIterator * const self, Record * const row,
		bool const charged)
	: _self (self), _row (row), _charged (charged)
{
} // SortIterator::OutputRow::OutputRow

SortIterator::OutputRow::~OutputRow ()
{
	if (_row == NULL)
		return;
	if (_charged)
		_self->releaseAccounted ((uint64_t) _row->accountedBytes ());
	delete _row;
	_row = NULL;
	_charged = false;
} // SortIterator::OutputRow::~OutputRow

Record * SortIterator::OutputRow::handoff ()
{
	Record * const row = _row;
	_row = NULL;
	_charged = false;
	return row;
} // SortIterator::OutputRow::handoff

Record * SortIterator::nextDistinctBody ()
{
	if (_emitNext != NULL)
	{
		Record * const row = _emitNext;
		_emitNext = NULL;
		if (_emitCharged)
			releaseAccounted ((uint64_t) row->accountedBytes ());
		_emitCharged = false;
		++ _output;
		return row;
	}

	for (;;)
	{
		bool charged = false;
		Record * const pulled = pullSorted (charged);
		if (pulled == NULL)
		{
			if (_emitNext != NULL)
			{
				Record * const late = _emitNext;
				_emitNext = NULL;
				if (_emitCharged)
					releaseAccounted ((uint64_t) late->accountedBytes ());
				_emitCharged = false;
				++ _output;
				return late;
			}
			finishDistinct ();
			return NULL;
		}

		OutputRow owned (this, pulled, charged);
		observeOrdered (* owned.get ());
		int fullCmp = -1;
		if (_hold != NULL)
		{
			++ _distinctComparisons;
			std::vector<int> const * const keys = _plan->_legacy ? NULL : & _plan->_keys;
			fullCmp = _hold->compareKeys (* owned.get (), keys, NULL);
		}
		if (fullCmp > 0)
			throw PlanError ("sorted output is not ordered");
		if (reducerDrops (* owned.get (), fullCmp))
		{
			++ _removed;
			continue;
		}

		if ( ! owned.charged ())
		{
			if ( ! charge ((uint64_t) owned.get ()->accountedBytes ()))
				throw PlanError ("distinct state does not fit in MEMORY_SIZE");
			owned.setCharged (true);
		}
		retainHold (* owned.get ());

		SortDefect const defect = _plan->_defect;
		if ( ! _defectUsed  &&  distinctEmitDefect (defect))
		{
			_defectUsed = true;
			if (defect == SortDistinctOmit)
				continue;
			if (defect == SortDistinctMutate)
				owned.get ()->setFieldText (0, "MUTATED");
			if (defect == SortDistinctRepeat)
			{
				Record * const again = owned.get ()->clone ();
				uint64_t const bytes = (uint64_t) again->accountedBytes ();
				if ( ! charge (bytes))
				{
					delete again;
					throw PlanError ("distinct state does not fit in MEMORY_SIZE");
				}
				_emitNext = again;
				_emitCharged = true;
			}
			if (defect == SortDistinctDisorder)
			{
				_emitCharged = owned.charged ();
				_emitNext = owned.handoff ();
				continue;
			}
		}

		if (owned.charged ())
			releaseAccounted ((uint64_t) owned.get ()->accountedBytes ());
		++ _output;
		return owned.handoff ();
	}
} // SortIterator::nextDistinctBody

Record * SortIterator::nextDistinct ()
{
	if (_sortedRun.failed  ||  _distinctRun.failed)
		throw PlanError ("distinct summary failed");
	try
	{
		return nextDistinctBody ();
	}
	catch (...)
	{
		_sortedRun.failed = true;
		_distinctRun.failed = true;
		throw;
	}
} // SortIterator::nextDistinct

void SortIterator::releaseCountKey ()
{
	if (_countKey == NULL)
		return;
	releaseAccounted (_countKeyBytes);
	delete _countKey;
	_countKey = NULL;
	_countKeyBytes = 0;
} // SortIterator::releaseCountKey

void SortIterator::adoptCountKey (Record * const key)
{
	// Drop the previous key before charging the new one. The output row, if
	// any, already owns the previous group's columns.
	if (_countKey != NULL)
	{
		releaseAccounted (_countKeyBytes);
		delete _countKey;
		_countKey = NULL;
		_countKeyBytes = 0;
	}
	uint64_t const bytes = (uint64_t) key->accountedBytes ();
	if ( ! charge (bytes))
	{
		delete key;
		throw PlanError ("count state does not fit in MEMORY_SIZE");
	}
	_countKey = key;
	_countKeyBytes = bytes;
} // SortIterator::adoptCountKey

void SortIterator::addGroupRow (Record const & row)
{
	if (countRowContributes (row, _plan->_counted, _plan->_countFault))
		bumpCount (_groupCount);
	++ _groupRows;
	if (_plan->_countFault == CountFaultOverflow  &&  _groupRows == 1)
		_groupCount = ~(uint64_t) 0;
} // SortIterator::addGroupRow

Record * SortIterator::closeGroup (bool const atEnd)
{
	CountFault const fault = _plan->_countFault;
	if (countSkip (_groupCount, fault, atEnd))
		return NULL;
	uint64_t const shown = countShown (_groupCount, fault, _groupsEmitted);
	Record * const out = countMakeOutput (* _countKey, shown);
	uint64_t const bytes = (uint64_t) out->accountedBytes ();
	if ( ! charge (bytes))
	{
		delete out;
		throw PlanError ("count state does not fit in MEMORY_SIZE");
	}
	++ _groupsEmitted;
	return out;
} // SortIterator::closeGroup

Record * SortIterator::handoffCount (OutputRow & owned, bool const atEnd)
{
	if (owned.get () == NULL)
		return NULL;
	CountFault const fault = _plan->_countFault;
	if ( ! _countFaultUsed  &&  fault == CountFaultMutate)
	{
		_countFaultUsed = true;
		owned.get ()->setFieldText (0, "MUTATED");
	}
	if ( ! _countFaultUsed  &&  fault == CountFaultRepeat)
	{
		_countFaultUsed = true;
		Record * const again = owned.get ()->clone ();
		uint64_t const bytes = (uint64_t) again->accountedBytes ();
		if ( ! charge (bytes))
		{
			delete again;
			throw PlanError ("count state does not fit in MEMORY_SIZE");
		}
		_emitNext = again;
		_emitCharged = true;
	}
	if ( ! _countFaultUsed  &&  fault == CountFaultDisorder  &&  ! atEnd)
	{
		_countFaultUsed = true;
		_emitCharged = true;
		_emitNext = owned.handoff ();
		return NULL;
	}
	releaseAccounted ((uint64_t) owned.get ()->accountedBytes ());
	++ _output;
	return owned.handoff ();
} // SortIterator::handoffCount

Record * SortIterator::nextCountBody ()
{
	if (_emitNext != NULL)
	{
		Record * const row = _emitNext;
		_emitNext = NULL;
		if (_emitCharged)
			releaseAccounted ((uint64_t) row->accountedBytes ());
		_emitCharged = false;
		++ _output;
		return row;
	}
	if (_countEof)
	{
		countObserveFinish (_obs, _sortedRun, _aggregateRun);
		return NULL;
	}

	std::vector<int> const & keys = _plan->_keys;
	for (;;)
	{
		bool charged = false;
		Record * const raw = pullSorted (charged);
		if (raw == NULL)
		{
			if ( ! _countOpen)
			{
				_countEof = true;
				countObserveFinish (_obs, _sortedRun, _aggregateRun);
				return NULL;
			}
			Record * const out = closeGroup (true);
			OutputRow emitted (this, out, out != NULL);
			_countOpen = false;
			releaseCountKey ();
			_countEof = true;
			if (emitted.get () == NULL)
			{
				countObserveFinish (_obs, _sortedRun, _aggregateRun);
				return NULL;
			}
			return handoffCount (emitted, true);
		}
		if ( ! charged)
		{
			if ( ! charge ((uint64_t) raw->accountedBytes ()))
			{
				delete raw;
				throw PlanError ("count state does not fit in MEMORY_SIZE");
			}
			charged = true;
		}
		OutputRow owned (this, raw, true);
		countObserveRow (_obs, * raw, keys, _plan->_counted, _sortedRun, _aggregateRun);
		if ( ! _countOpen)
		{
			adoptCountKey (countProject (* raw, keys));
			_groupCount = 0;
			_groupRows = 0;
			_countOpen = true;
			addGroupRow (* raw);
			continue;
		}
		++ _groupComparisons;
		int const cmp = countClassify (* _countKey, * raw, keys, _plan->_countFault);
		if (cmp > 0)
			throw PlanError ("sorted output is not ordered");
		if (cmp == 0)
		{
			addGroupRow (* raw);
			continue;
		}
		Record * const out = closeGroup (false);
		// Own the output before the next key is allocated. Then drop the old
		// key so its bytes are free for that allocation.
		OutputRow emitted (this, out, out != NULL);
		releaseCountKey ();
		adoptCountKey (countProject (* raw, keys));
		_groupCount = 0;
		_groupRows = 0;
		addGroupRow (* raw);
		if (emitted.get () == NULL)
			continue;
		Record * const handed = handoffCount (emitted, false);
		if (handed == NULL)
			continue;
		return handed;
	}
} // SortIterator::nextCountBody

Record * SortIterator::nextCount ()
{
	if (_sortedRun.failed  ||  _aggregateRun.failed)
		throw PlanError ("count summary failed");
	try
	{
		return nextCountBody ();
	}
	catch (...)
	{
		_sortedRun.failed = true;
		_aggregateRun.failed = true;
		throw;
	}
} // SortIterator::nextCount

Record * SortIterator::next ()
{
	TRACE (false);
	SortOwnerScope const owned (this);
	// Output allocations belong to this sort. A caller that set a scratch
	// phase (a join reading its child) must not inherit the replacement row.
	childAllocPhase (0);
    try
    {
        if(_tiers && _streamFailed) throw PlanError("sort stream failed");
        // Reducers retain their established terminal error and summary flags.
        if (_plan->_mode == DISTINCT) { Record *r=nextDistinct(); if(!r) finishTierStorage(); return r; }
        if (_plan->_mode == COUNT) { Record *r=nextCount(); if(!r) finishTierStorage(); return r; }
        if (_streamFailed) throw PlanError ("sort stream failed");
        bool charged = false;
        Record *r=pullSorted(charged); if(!r) finishTierStorage(); return r;
    }
    catch (...)
    {
        _streamFailed = true;
        if(_tiers) {
            _sortedRun.failed=_distinctRun.failed=_aggregateRun.failed=true;
            _sortedRun.complete=_distinctRun.complete=_aggregateRun.complete=false;
            try { finishTierStorage(); } catch(...) {}
        }
        if (_external)
            for (size_t i = 0; i < _external->cursors.size (); ++i)
                if (_external->cursors[i].reader)
                    _external->cursors[i].reader->stopReadAhead (_readAheadStats);
        throw;
    }
} // SortIterator::next

void SortIterator::finishTierStorage()
{
    if(!_tiers) return;
    if(_ovc) { delete _ovc; _ovc=NULL; releaseAccounted(_ovcBytes); }
    if(_external) {
        uint64_t released=sizeof(SortExternal);
        released=tierAdd(released,_external->treeBytes);
        released=tierAdd(released,_external->cursors.capacity()*sizeof(Cursor));
        released=tierAdd(released,_external->resident.capacity()*sizeof(Record *));
        for(size_t i=0;i<_external->resident.size();++i)
            if(_external->resident[i]) released=tierAdd(released,_external->resident[i]->accountedBytes());
        for(size_t i=0;i<_external->cursors.size();++i) {
            Cursor &cursor=_external->cursors[i];
            if(cursor.row) released=tierAdd(released,cursor.rowBytes);
            RunReader *r=cursor.reader;
            if(r) {
                r->stopReadAhead(_readAheadStats);
                _tiers->stats[_tiers->finalRuns[i].tier].readBytes+=r->bytesRead();
                _finalReadBytes+=r->bytesRead(); _runDataRead+=r->bytesRead(); _bytesRead+=r->bytesRead();
                released=tierAdd(released,sizeof(RunReader)+(uint64_t)HDD_PAGE_SIZE);
            }
        }
        delete _external; _external=NULL;
        releaseAccounted(released);
    }
    _tiers->cleanup(true);
}

InputPeek SortIterator::peekNext (uint64_t const room)
{
	(void) room;
	if (_plan->_mode == COUNT)
	{
		// The next aggregate row is not known until the group ends, and the
		// child's row size is not this operator's output size.
		if (_emitNext != NULL)
			return InputPeek::known ((uint64_t) _emitNext->accountedBytes ());
		if (_countEof  &&  _emitNext == NULL)
			return InputPeek::eof ();
		return InputPeek::unknown ();
	}
	if (_plan->_mode == DISTINCT  &&  _emitNext != NULL)
		return InputPeek::known ((uint64_t) _emitNext->accountedBytes ());
	if (_external == NULL)
	{
		if (_produced >= _rows.size ())
			return InputPeek::eof ();
		if (_plan->_mode == DISTINCT  &&  sameAsHold (* _rows [_produced]))
			return InputPeek::unknown ();
		return InputPeek::known ((uint64_t) _rows [_produced]->accountedBytes ());
	}
	if (streamWinner () < 0)
		return InputPeek::eof ();
	Cursor const & top = _external->cursors [(size_t) streamWinner ()];
	if (_plan->_mode == DISTINCT  &&  top.row != NULL  &&  sameAsHold (* top.row))
		return InputPeek::unknown ();
	return InputPeek::known (top.rowBytes);
} // SortIterator::peekNext

RowCount SortIterator::inputCount () const
{
	return _consumed;
} // SortIterator::inputCount

RowCount SortIterator::outputCount () const
{
	return _output;
} // SortIterator::outputCount

RowCount SortIterator::producedCount () const
{
	return _produced;
} // SortIterator::producedCount

WitnessRun const * SortIterator::sortedSummary () const
{
	if (_plan->_mode != DISTINCT  &&  _plan->_mode != COUNT)
		return NULL;
	return & _sortedRun;
} // SortIterator::sortedSummary

WitnessRun const * SortIterator::distinctSummary () const
{
	if (_plan->_mode != DISTINCT)
		return NULL;
	return & _distinctRun;
} // SortIterator::distinctSummary

WitnessRun const * SortIterator::aggregateSummary () const
{
	if (_plan->_mode != COUNT)
		return NULL;
	return & _aggregateRun;
} // SortIterator::aggregateSummary

uint64_t SortIterator::comparisonCount () const
{
	return _comparisons;
} // SortIterator::comparisonCount

uint64_t SortIterator::fieldComparisonCount () const
{
	return _fieldComparisons;
} // SortIterator::fieldComparisonCount

int SortIterator::compareRows (Record const & left, Record const & right)
{
	// One call is one key tuple, however many columns it looks at.
	++ _comparisons;
	if (_countingMerge)
		++ _mergeComparisons;
	else
		++ _runGenComparisons;
	uint64_t fields = 0;
	std::vector<int> const * const keys = _plan->_legacy ? NULL : & _plan->_keys;
	int const cmp = left.compareKeys (right, keys, & fields);
	_fieldComparisons += fields;
	return cmp;
} // SortIterator::compareRows

void SortIterator::applyDefect ()
{
	if (_plan->_defect == SortOk  ||  _rows.empty ())
		return;
	if (distinctEmitDefect (_plan->_defect)
			||  _plan->_defect == SortDistinctFirstColumn)
		return;

	try
	{
	if (_plan->_defect == SortDropLast)
	{
		releaseAccounted ((uint64_t) _rows.back ()->accountedBytes ());
		delete _rows.back ();
		_rows.pop_back ();
		_consumed = (RowCount) _rows.size ();
		_output = _consumed;
		return;
	}

	if (_plan->_defect == SortMutateNonKey)
	{
		int const column = _rows [0]->columns () > 1 ? 1 : 0;
		_rows [0]->setFieldText (column, "MUTATED");
		return;
	}

	// Swap two rows whose keys differ. compareKeys here is not counted:
	// this is a test defect, not part of the sort.
	std::vector<int> const * const keys = _plan->_legacy ? NULL : & _plan->_keys;
	for (size_t i = 1;  i < _rows.size ();  ++ i)
	{
		if (_rows [0]->compareKeys (* _rows [i], keys, NULL) != 0)
		{
			Record * const tmp = _rows [0];
			_rows [0] = _rows [i];
			_rows [i] = tmp;
			return;
		}
	}
	}
	catch (...)
	{
		for (size_t i = 0;  i < _rows.size ();  ++ i)
		{
			delete _rows [i];
			_rows [i] = NULL;
		}
		_rows.clear ();
		throw;
	}
} // SortIterator::applyDefect

void SortIterator::materializeDefect ()
{
	std::vector<Record *> gathered;
	try
	{
		for (;;)
		{
			Record * const row = next ();
			if (row == NULL)
				break;
			// next () handed the row off and dropped its charge. The defect
			// editor releases that charge again when it deletes a row, so
			// put the row back on the ledger first.
			uint64_t const bytes = (uint64_t) row->accountedBytes ();
			if ( ! charge (bytes))
			{
				delete row;
				throw PlanError ("minimum spill working set does not fit in MEMORY_SIZE");
			}
			gathered.push_back (row);
		}
	}
	catch (...)
	{
		for (size_t i = 0;  i < gathered.size ();  ++ i)
		{
			releaseAccounted ((uint64_t) gathered [i]->accountedBytes ());
			delete gathered [i];
			gathered [i] = NULL;
		}
		throw;
	}

	delete _external;
	_external = NULL;
	_rows.swap (gathered);
	_produced = 0;
	_consumed = (RowCount) _rows.size ();
	_output = _consumed;
	applyDefect ();
} // SortIterator::materializeDefect

int SortIterator::liveCount ()
{
	return g_liveSorts;
} // SortIterator::liveCount

size_t SortIterator::loadPointerReallocations ()
{
	return g_loadPointerReallocs;
} // SortIterator::loadPointerReallocations

// Bottom-up stable merge sort of the record pointers in [0, limit).
// rows[limit:] is not read or written. N below is that prefix, not the
// whole vector.
//
// Time: O(N log N) comparisons and pointer moves when the range is not
// monotonic. Extra space is one auxiliary array of N Record pointers,
// allocated once and reused for every merge that actually runs. That is
// N * sizeof(Record*), not another copy of the records. The array aliases
// the sorted vector; it is not a second owner, and it is released when this
// function returns, before the caller starts consuming.
//
// Adaptive mode, the default, first compares adjacent rows. One comparison
// updates both "non-decreasing" and "strictly decreasing". N < 2 compares
// nothing and allocates nothing. A non-decreasing range, including one whose
// keys are all equal, keeps its order and does not allocate the auxiliary
// array. A strictly decreasing range reverses only the pointers in [0, N).
// A decreasing range that contains an equal key is not reversed: that would
// swap the original order of the equal rows. It uses the stable merge below.
// Those detection comparisons are counted.
//
// Two adjacent runs that are already in order are not merged. The next pass
// reads the row vector, so a skipped merge must not leave the auxiliary
// array as the source of truth. Equal keys at the boundary stay in their
// earlier order because the skip requires left's last key <= right's first.
//
// With adaptive mode off, the loop is the original merge sort. A merge of
// a+b records performs at most a+b-1 comparisons. Each pass covers disjoint
// merges, so a pass performs at most N-1 comparisons. There are ceil(log2(N))
// passes for N >= 2, and
//
//     comparisons <= (N - 1) * ceil(log2(N))    for N >= 2, adaptive off
//
// Adaptive mode can spend N-1 detection comparisons and still fall through,
// then one boundary comparison for each merge on top of the same merge tree.
// There are at most N-1 merges. Detection and boundary comparisons are inside
// the bound:
//
//     comparisons <= (N - 1) * (ceil(log2(N)) + 2)  for N >= 2, adaptive on
//     comparisons == 0                              for N < 2
//
// Cache-sized runs use the same merge tree. Each cache block is a power of
// two. Blocks are sorted fully first; merges then continue from that width
// across the whole range. Key comparison counts match cache-off for the same
// adaptive setting. The logical workset of a k-row block is estimated as
//
//     sum(accountedBytes) + 2 * k * sizeof(Record*)
//
// using a one-pass scan for the total and the max row. That estimate does not
// include allocator headers or cache-line padding and does not prove hardware
// residency. The full-range auxiliary array is still charged and allocated.
//
// log2(N!) is the information-theoretic lower bound on the worst-case number
// of comparisons needed to sort N distinct keys. One run of this sort is not
// required to equal that number: some inputs use fewer comparisons, and the
// worst input for this algorithm can use more, up to the bound above.
bool SortIterator::monotonicFastPath (std::vector<Record *> & rows, size_t const n)
{
	bool nonDecreasing = true;
	bool strictDecreasing = true;
	for (size_t i = 1;  i < n;  ++ i)
	{
		int const cmp = compareRows (* rows [i - 1], * rows [i]);
		++ _adaptiveDetect;
		// cmp > 0 is a descent. cmp <= 0 is not a strict descent.
		// One comparison never clears both: the next neighbor can.
		if (cmp > 0)
			nonDecreasing = false;
		if (cmp <= 0)
			strictDecreasing = false;
		if ( ! nonDecreasing  &&  ! strictDecreasing)
			return false;
	}
	if (nonDecreasing)
	{
		++ _batchAscending;
		return true;
	}
	if ( ! strictDecreasing)
		return false;

	for (size_t i = 0;  i < n / 2;  ++ i)
	{
		Record * const earlier = rows [i];
		rows [i] = rows [n - 1 - i];
		rows [n - 1 - i] = earlier;
	}
	++ _batchStrictDescending;
	return true;
} // SortIterator::monotonicFastPath

void SortIterator::mergeAdjacent (std::vector<Record *> & rows,
		std::vector<Record *> & aux,
		size_t const left, size_t const mid, size_t const right)
{
	if (mid <= left  ||  right <= mid)
		return;
	bool merged = false;
	if (_adaptiveEnabled)
	{
		bool const pair = mid == left + 1  &&  right == mid + 1;
		int const cmp = compareRows (* rows [mid - 1], * rows [mid]);
		++ _adaptiveBoundary;
		if (cmp <= 0)
			++ _skippedMerges;
		else if (pair)
		{
			Record * const earlier = rows [left];
			rows [left] = rows [mid];
			rows [mid] = earlier;
		}
		else
			merged = true;
	}
	else
		merged = true;
	if (merged)
		mergeRange (rows, aux, left, mid, right);
} // SortIterator::mergeAdjacent

void SortIterator::mergeBottomUp (std::vector<Record *> & rows,
		std::vector<Record *> & aux,
		size_t const lo, size_t const hi, size_t const startWidth)
{
	if (hi <= lo + 1  ||  startWidth == 0)
		return;
	size_t const n = hi - lo;
	size_t width = startWidth;
	while (width < n)
	{
		size_t left = lo;
		while (left < hi)
		{
			size_t const mid = (width <= hi - left) ? left + width : hi;
			size_t const right = (width <= (hi - left) / 2)
					? left + (width * 2) : hi;
			mergeAdjacent (rows, aux, left, mid, right);
			if (right >= hi)
				break;
			left = right;
		}
		if (width > n / 2)
			break;
		if (width > (~(size_t) 0) / 2)
			break;
		width *= 2;
	}
} // SortIterator::mergeBottomUp

size_t SortIterator::chooseCacheBlock (std::vector<Record *> const & rows,
		size_t const n, uint64_t & worksetBound, uint64_t & wholeWorkset)
{
	worksetBound = 0;
	wholeWorkset = 0;
	_cacheLastFallback = 0;
	if ( ! _cacheRunsEnabled  ||  n < 2)
		return 0;

	uint64_t const cache = (uint64_t) CACHE_SIZE;
	if (cache == 0)
	{
		++ _cacheFallbacks;
		_cacheLastFallback = 1;
		return 0;
	}

	uint64_t totalRecords = 0;
	uint64_t maxRow = 0;
	for (size_t i = 0;  i < n;  ++ i)
	{
		uint64_t const bytes = rows [i] == NULL ? 0
				: (uint64_t) rows [i]->accountedBytes ();
		if (totalRecords > (~(uint64_t) 0) - bytes)
			totalRecords = ~(uint64_t) 0;
		else
			totalRecords += bytes;
		if (bytes > maxRow)
			maxRow = bytes;
	}

	uint64_t pointerPair = 0;
	if (n > (~(uint64_t) 0) / (2 * sizeof (Record *)))
		pointerPair = ~(uint64_t) 0;
	else
		pointerPair = (uint64_t) n * (uint64_t) (2 * sizeof (Record *));
	if (totalRecords > (~(uint64_t) 0) - pointerPair)
		wholeWorkset = ~(uint64_t) 0;
	else
		wholeWorkset = totalRecords + pointerPair;
	if (wholeWorkset <= cache)
	{
		worksetBound = wholeWorkset;
		return 0;
	}

	uint64_t const pointerCost = (uint64_t) (2 * sizeof (Record *));
	if (maxRow > (~(uint64_t) 0) - pointerCost)
	{
		++ _cacheFallbacks;
		_cacheLastFallback = 2;
		return 0;
	}
	uint64_t const perRow = maxRow + pointerCost;
	if (perRow == 0  ||  cache / perRow < 2)
	{
		++ _cacheFallbacks;
		_cacheLastFallback = (cache / (perRow == 0 ? 1 : perRow) < 2) ? 2 : 3;
		return 0;
	}
	size_t maxRows = (size_t) (cache / perRow);
	if (maxRows < 2)
	{
		++ _cacheFallbacks;
		_cacheLastFallback = 3;
		return 0;
	}
	if (maxRows > n)
		maxRows = n;

	size_t block = 1;
	while (block <= maxRows / 2)
		block *= 2;
	if (block < 2)
	{
		++ _cacheFallbacks;
		_cacheLastFallback = 3;
		return 0;
	}
	if (block >= n)
	{
		worksetBound = wholeWorkset;
		return 0;
	}

	uint64_t bound = 0;
	if (maxRow > (~(uint64_t) 0) / block)
		bound = ~(uint64_t) 0;
	else
		bound = (uint64_t) block * maxRow;
	uint64_t const blockPointers = (uint64_t) block * pointerCost;
	if (bound > (~(uint64_t) 0) - blockPointers)
		bound = ~(uint64_t) 0;
	else
		bound += blockPointers;
	worksetBound = bound;
	return block;
} // SortIterator::chooseCacheBlock

void SortIterator::sortRows (std::vector<Record *> & rows, size_t const limit)
{
	size_t const n = limit < rows.size () ? limit : rows.size ();
	if (n < 2)
		return;

	if (_adaptiveEnabled  &&  monotonicFastPath (rows, n))
	{
		++ _cacheAdaptiveBypass;
		return;
	}

	uint64_t auxAccounted = auxiliaryBytes (n);
	if (auxAccounted != 0  &&  ! charge (auxAccounted))
		throw PlanError ("minimum spill working set does not fit in MEMORY_SIZE");

	try
	{
	std::vector<Record *> aux;
	aux.reserve (n);
	if ((uint64_t) aux.capacity () * (uint64_t) sizeof (Record *) > auxAccounted)
	{
		uint64_t const extra = (uint64_t) aux.capacity () * (uint64_t) sizeof (Record *)
				- auxAccounted;
		if ( ! charge (extra))
			throw PlanError ("minimum spill working set does not fit in MEMORY_SIZE");
		auxAccounted += extra;
	}
	aux.resize (n, (Record *) NULL);

	uint64_t worksetBound = 0;
	uint64_t wholeWorkset = 0;
	size_t const block = chooseCacheBlock (rows, n, worksetBound, wholeWorkset);
	_cacheLastBlockWidth = block;
	if (worksetBound > _cacheWorksetBound)
		_cacheWorksetBound = worksetBound;

	if (block >= 2  &&  block < n)
	{
		++ _cacheSplitBatches;
		size_t subruns = 0;
		for (size_t start = 0;  start < n;  )
		{
			size_t const remain = n - start;
			size_t const len = remain < block ? remain : block;
			size_t const end = start + len;
			mergeBottomUp (rows, aux, start, end, 1);
#ifdef CS764_CACHE_VERIFY
			// Test-only readonly observer. Independent of sort statistics.
			{
				bool ordered = true;
				std::vector<int> const * const keys = _plan->_legacy ? NULL
						: & _plan->_keys;
				for (size_t i = start + 1;  i < end;  ++ i)
				{
					++ _cacheVerifyComparisons;
					if (rows [i - 1]->compareKeys (* rows [i], keys, NULL) > 0)
					{
						ordered = false;
						break;
					}
				}
				if (ordered)
					++ _cacheVerifiedBlocks;
			}
#endif
			++ subruns;
			if (_cacheMinSubrunRows == ~(uint64_t) 0
					||  (uint64_t) len < _cacheMinSubrunRows)
				_cacheMinSubrunRows = (uint64_t) len;
			if ((uint64_t) len > _cacheMaxSubrunRows)
				_cacheMaxSubrunRows = (uint64_t) len;
			start = end;
		}
		_cacheSubruns += (uint64_t) subruns;

		size_t levels = 0;
		size_t width = block;
		size_t span = n;
		while (width < span)
		{
			++ levels;
			if (width > span / 2)
				break;
			if (width > (~(size_t) 0) / 2)
				break;
			width *= 2;
		}
		_cacheInterLevels += (uint64_t) levels;
		mergeBottomUp (rows, aux, 0, n, block);
	}
	else
		mergeBottomUp (rows, aux, 0, n, 1);

	for (size_t i = 0;  i < aux.size ();  ++ i)
		aux [i] = NULL;
	}
	catch (...)
	{
		if (auxAccounted != 0)
			releaseAccounted (auxAccounted);
		throw;
	}
	if (auxAccounted != 0)
		releaseAccounted (auxAccounted);
} // SortIterator::sortRows

void exerciseSortRange (SortIterator & iterator, std::vector<Record *> & rows,
		size_t const limit)
{
	iterator.sortRows (rows, limit);
} // exerciseSortRange

void SortIterator::mergeRange (std::vector<Record *> & rows,
		std::vector<Record *> & aux,
		size_t const left, size_t const mid, size_t const right)
{
	if (mid <= left  ||  right <= mid)
		return;

	for (size_t i = left;  i < right;  ++ i)
		aux [i] = rows [i];

	size_t i = left;
	size_t j = mid;
	size_t k = left;
	while (i < mid  &&  j < right)
	{
		// Count only comparisons performed by the sort itself.
		int const cmp = compareRows (* aux [i], * aux [j]);
		if (cmp <= 0)
			rows [k ++] = aux [i ++];  // stable: the earlier record wins ties
		else
			rows [k ++] = aux [j ++];
	}
	while (i < mid)
		rows [k ++] = aux [i ++];
	while (j < right)
		rows [k ++] = aux [j ++];

	for (size_t t = left;  t < right;  ++ t)
		aux [t] = NULL;
} // SortIterator::mergeRange

// log2(N!) = sum_{k=2..N} log2(k). N < 2 yields 0 so callers can skip
// a ratio instead of dividing by zero. This is a reference value, not a
// target each input is expected to hit.
static double log2Factorial (RowCount const n)
{
	if (n < 2)
		return 0.0;

	double sum = 0.0;
	for (RowCount k = 2;  k <= n;  ++ k)
		sum += log ((double) k) / log (2.0);
	return sum;
} // log2Factorial

void SortIterator::printStats () const
{
    fprintf(stderr,"sort-stats-tiers tier_requested=%d tier_enabled=%d tier_ssd_limit=%llu tier_hdd_limit=%llu tier_fallbacks=%llu tier_mixed_groups=%llu tier_mixed_final=%llu tier_resident_disk=%llu tier_ssd_device=%llu tier_hdd_device=%llu tier_same_device=%d tier_control_quota=0 tier_control_write=%llu tier_control_read=%llu",
        _tiersRequested?1:0,_tiers?1:0,
        (unsigned long long)(_tiers?_tiers->limits[0]:0),(unsigned long long)(_tiers?_tiers->limits[1]:0),
        (unsigned long long)(_tiers?_tiers->fallbacks:0),(unsigned long long)(_tiers?_tiers->mixedGroups:0),
        (unsigned long long)(_tiers?_tiers->mixedFinal:0),(unsigned long long)(_tiers?_tiers->residentDisk:0),
        (unsigned long long)(_tiers?_tiers->devices[0]:0),(unsigned long long)(_tiers?_tiers->devices[1]:0),
        _tiers && _tiers->devices[0]==_tiers->devices[1]?1:0,
        (unsigned long long)_manifestWrite,(unsigned long long)_manifestRead);
    for(int t=0;t<2;++t) {
        TierCounters empty; TierCounters const &s=_tiers?_tiers->stats[t]:empty;
        char const *n=t==0?"ssd":"hdd";
        fprintf(stderr," tier_%s_initial_runs=%llu tier_%s_initial_rows=%llu tier_%s_initial_bytes=%llu tier_%s_intermediate_runs=%llu tier_%s_intermediate_rows=%llu tier_%s_intermediate_bytes=%llu tier_%s_read_bytes=%llu tier_%s_write_bytes=%llu tier_%s_committed=%llu tier_%s_reserved=%llu tier_%s_peak=%llu tier_%s_deleted_runs=%llu tier_%s_deleted_bytes=%llu tier_%s_reuse_runs=%llu tier_%s_reuse_bytes=%llu",
            n,(unsigned long long)s.initialRuns,n,(unsigned long long)s.initialRows,n,(unsigned long long)s.initialBytes,
            n,(unsigned long long)s.intermediateRuns,n,(unsigned long long)s.intermediateRows,n,(unsigned long long)s.intermediateBytes,
            n,(unsigned long long)s.readBytes,n,(unsigned long long)s.writeBytes,n,(unsigned long long)s.committed,n,(unsigned long long)s.reserved,
            n,(unsigned long long)s.peak,n,(unsigned long long)s.deletedRuns,n,(unsigned long long)s.deletedBytes,n,(unsigned long long)s.reuseRuns,n,(unsigned long long)s.reuseBytes);
    }
    fputc('\n',stderr);

	// N is the number of rows sorted, before DISTINCT drops any of them.
	double const lower = log2Factorial (_consumed);
	fprintf (stderr,
			"sort-stats input=%lu output=%lu produced=%lu comparisons=%lu log2_n_factorial=%.10f\n",
			(unsigned long) _consumed,
			(unsigned long) _output,
			(unsigned long) _produced,
			(unsigned long) _comparisons,
			lower);
	if (_consumed >= 2  &&  lower > 0.0)
		fprintf (stderr,
				"sort-stats-ratio comparisons_over_log2_n_factorial=%.10f\n",
				(double) _comparisons / lower);
	if (_plan->_mode == DISTINCT)
		fprintf (stderr,
				"sort-stats-distinct input=%lu output=%lu removed=%lu distinct_comparisons=%lu\n",
				(unsigned long) _consumed,
				(unsigned long) _output,
				(unsigned long) _removed,
				(unsigned long) _distinctComparisons);
	if (_plan->_mode == COUNT)
		fprintf (stderr,
				"sort-stats-count input=%lu output=%lu group_comparisons=%lu\n",
				(unsigned long) _consumed,
				(unsigned long) _output,
				(unsigned long) _groupComparisons);
    fprintf(stderr,"sort-stats-ovc ovc_requested=%d ovc_enabled=%d ovc_fallback=%s "
        "ovc_full_scan_control=%d ovc_code_only=%llu ovc_offset_decisions=%llu ovc_value_decisions=%llu "
        "ovc_continuations=%llu ovc_initial=%llu ovc_successor=%llu ovc_comparisons=%llu "
        "ovc_symbols=%llu ovc_key_bytes=%llu ovc_equalities=%llu ovc_empty=%llu "
        "ovc_metadata_bytes=%llu ovc_metadata_peak=%llu ovc_work_measured=%d "
        "ovc_tuple_total=%llu ovc_legacy_comparisons=%llu\n",
        _ovcRequested?1:0,_ovcBytes?1:0,_ovcFallback,_ovcControl?1:0,
        (unsigned long long)_ovcStats.codeOnly,(unsigned long long)_ovcStats.offsets,
        (unsigned long long)_ovcStats.values,(unsigned long long)_ovcStats.continuation,
        (unsigned long long)_ovcStats.initial,(unsigned long long)_ovcStats.successor,
        (unsigned long long)_ovcStats.comparisons(),(unsigned long long)_ovcStats.symbols,
        (unsigned long long)_ovcStats.bytes,(unsigned long long)_ovcStats.equalities,
        (unsigned long long)_ovcStats.empty,(unsigned long long)_ovcBytes,
        (unsigned long long)_ovcBytes,_ovcBytes?1:0,
        (unsigned long long)_comparisons,
        (unsigned long long)(_comparisons-_ovcStats.comparisons()));
    fprintf (stderr, "sort-stats-read-ahead ra_requested=%d ra_enabled=%d "
        "ra_fallback=%s ra_workers_started=%llu ra_workers_ended=%llu "
        "ra_max_alive=%llu ra_requests=%llu ra_reads=%llu ra_off_thread_reads=%llu "
        "ra_used_blocks=%llu ra_used_bytes=%llu ra_waits=%llu ra_discarded_bytes=%llu "
        "ra_raw_pread_bytes=%llu ra_block_bytes=%llu ra_control_bytes=%llu "
        "ra_reader_buffer_bytes=%llu ra_controlled_alloc_bytes=%llu ra_peak_accounted=%llu\n",
        _readAheadEnabled ? 1 : 0, _readAheadStats.starts ? 1 : 0,
        _readAheadFallback,
        (unsigned long long) _readAheadStats.starts,
        (unsigned long long) _readAheadStats.ends,
        (unsigned long long) _readAheadStats.maxAlive,
        (unsigned long long) _readAheadStats.requests,
        (unsigned long long) _readAheadStats.reads,
        (unsigned long long) _readAheadStats.offThreadReads,
        (unsigned long long) _readAheadStats.usedBlocks,
        (unsigned long long) _readAheadStats.usedBytes,
        (unsigned long long) _readAheadStats.waits,
        (unsigned long long) _readAheadStats.discarded,
        (unsigned long long) _readAheadStats.rawBytes,
        (unsigned long long) _readAheadStats.blockBytes,
        (unsigned long long) _readAheadStats.controlBytes,
        (unsigned long long) HDD_PAGE_SIZE,
        (unsigned long long) (_readAheadStats.starts ? sizeof (RunReader) + HDD_PAGE_SIZE : 0),
        (unsigned long long) _peakAccounted);
	fprintf (stderr, "sort-stats-fields field_comparisons=%lu\n",
			(unsigned long) _fieldComparisons);
	// batch_* counts sortRows ranges, not initial_disk_runs.
	fprintf (stderr,
			"sort-stats-adaptive enabled=%d detect_comparisons=%lu "
			"boundary_comparisons=%lu batch_ascending=%lu "
			"batch_strict_descending=%lu skipped_merges=%lu\n",
			_adaptiveEnabled ? 1 : 0,
			(unsigned long) _adaptiveDetect,
			(unsigned long) _adaptiveBoundary,
			(unsigned long) _batchAscending,
			(unsigned long) _batchStrictDescending,
			(unsigned long) _skippedMerges);
	// cache_* fields are prefixed so they do not collide with adaptive's
	// enabled= when collectors merge key=value tokens. cache_subruns are
	// in-memory partitions of a sortRows range, not initial_disk_runs.
	// cache_verify_* is filled only under CS764_CACHE_VERIFY; production
	// builds leave verified_blocks at 0 and do not claim a check ran.
	uint64_t const cacheMin = _cacheSubruns == 0 ? 0 : _cacheMinSubrunRows;
	char const * fallback = "none";
	if (_cacheLastFallback == 1)
		fallback = "cache_zero";
	else if (_cacheLastFallback == 2)
		fallback = "row_too_large";
	else if (_cacheLastFallback == 3)
		fallback = "below_two";
#ifdef CS764_CACHE_VERIFY
	int const verifyEnabled = 1;
#else
	int const verifyEnabled = 0;
#endif
	fprintf (stderr,
			"sort-stats-cache cache_enabled=%d cache_size=%lu "
			"cache_split_batches=%lu cache_subruns=%lu "
			"cache_min_subrun_rows=%lu cache_max_subrun_rows=%lu "
			"cache_workset_bound=%lu cache_inter_levels=%lu "
			"cache_adaptive_bypass=%lu cache_fallbacks=%lu "
			"cache_last_fallback=%s cache_verify_enabled=%d "
			"cache_verified_blocks=%lu cache_verify_comparisons=%lu "
			"cache_last_block_width=%lu\n",
			_cacheRunsEnabled ? 1 : 0,
			(unsigned long) CACHE_SIZE,
			(unsigned long) _cacheSplitBatches,
			(unsigned long) _cacheSubruns,
			(unsigned long) cacheMin,
			(unsigned long) _cacheMaxSubrunRows,
			(unsigned long) _cacheWorksetBound,
			(unsigned long) _cacheInterLevels,
			(unsigned long) _cacheAdaptiveBypass,
			(unsigned long) _cacheFallbacks,
			fallback,
			verifyEnabled,
			(unsigned long) _cacheVerifiedBlocks,
			(unsigned long) _cacheVerifyComparisons,
			(unsigned long) _cacheLastBlockWidth);
	fprintf (stderr,
			"sort-stats-note log2(N!) is the information-theoretic lower bound on the "
			"worst-case number of comparisons for sorting N distinct keys. A single run "
			"need not equal it. The ratio is omitted when N < 2 to avoid division by zero. "
			"comparisons counts one key tuple. field_comparisons counts columns examined "
			"inside those tuples and does not include witness checks.\n");
	fprintf (stderr,
			"sort-stats-external runs=%lu merge_rounds=%lu fan_in=%lu fan_in_limit=%lu "
			"intermediate_fan_in=%lu\n",
			(unsigned long) _initialRuns,
			(unsigned long) _mergeRounds,
			(unsigned long) _fanIn,
			(unsigned long) _fanInLimit,
			(unsigned long) _intermediateFanIn);
	fprintf (stderr,
			"sort-stats-external-comparisons run_generation=%lu merge=%lu\n",
			(unsigned long) _runGenComparisons,
			(unsigned long) _mergeComparisons);
	fprintf (stderr,
			"sort-stats-external-io write_bytes=%lu read_bytes=%lu "
			"fwrite_bytes=%lu serialized_run_bytes=%lu "
			"resident_spill_rows=%lu keep_rewrite_rows=%lu\n",
			(unsigned long) _bytesWritten,
			(unsigned long) _bytesRead,
			(unsigned long) _fwriteBytes,
			(unsigned long) _runDataWrite,
			(unsigned long) _choiceSpillRows,
			(unsigned long) _choiceKeepRows);
	uint64_t const minRows = _initialRuns == 0 ? 0 : _initialMinRows;
	uint64_t const minBytes = _initialRuns == 0 ? 0 : _initialMinBytes;
	fprintf (stderr,
			"sort-stats-runs input=%lu initial_disk_runs=%lu resident_rows=%lu resident_bytes=%lu "
			"initial_disk_rows=%lu initial_disk_bytes=%lu initial_min_rows=%lu initial_max_rows=%lu "
			"initial_min_bytes=%lu initial_max_bytes=%lu "
			"intermediate_in_rows=%lu intermediate_in_bytes=%lu "
			"intermediate_out_rows=%lu intermediate_out_bytes=%lu "
			"final_read_bytes=%lu manifest_write=%lu manifest_read=%lu "
			"run_data_write=%lu run_data_read=%lu\n",
			(unsigned long) _consumed,
			(unsigned long) _initialRuns,
			(unsigned long) _residentRows,
			(unsigned long) _residentBytes,
			(unsigned long) _initialDiskRows,
			(unsigned long) _initialDiskBytes,
			(unsigned long) minRows,
			(unsigned long) _initialMaxRows,
			(unsigned long) minBytes,
			(unsigned long) _initialMaxBytes,
			(unsigned long) _intermediateInRows,
			(unsigned long) _intermediateInBytes,
			(unsigned long) _intermediateOutRows,
			(unsigned long) _intermediateOutBytes,
			(unsigned long) _finalReadBytes,
			(unsigned long) _manifestWrite,
			(unsigned long) _manifestRead,
			(unsigned long) _runDataWrite,
			(unsigned long) _runDataRead);
	fprintf (stderr,
			"sort-stats-note accounted_bytes is the charged working set. "
			"serialized run bytes are initial_disk_bytes and intermediate_*_bytes. "
			"write_bytes and fwrite_bytes count program writes, including the "
			"8-byte row-count rewrite in RunWriter::finish. serialized_run_bytes is the "
			"run file size without that rewrite. Neither is a physical disk transfer "
			"or Scan input I/O.\n");
	fprintf (stderr,
			"sort-stats-external-memory peak_accounted=%lu budget=%lu\n",
			(unsigned long) _peakAccounted,
			(unsigned long) MEMORY_SIZE);
	fprintf (stderr,
			"sort-stats-external-note merge_rounds is a pass that merges two or more runs. "
			"The final next() pass counts only when it merges. Zero runs means the input "
			"stayed in memory. Run metadata is a disk manifest, not a resident list of every run. "
			"write_bytes counts program writes; read_bytes counts delivered run/manifest bytes, not physical disk transfers. "
			"peak_accounted is this SortIterator's operator-new working set, including buffer "
			"overlap while a container grows, and is not process RSS.\n");
	fflush (stderr);
} // SortIterator::printStats

bool SortIterator::charge (uint64_t const bytes)
{
	if (bytes > (uint64_t) MEMORY_SIZE)
		return false;
	if (_accounted > (uint64_t) MEMORY_SIZE - bytes)
		return false;
	_accounted += bytes;
	if (_accounted > _peakAccounted)
		_peakAccounted = _accounted;
	return true;
} // SortIterator::charge

void SortIterator::releaseAccounted (uint64_t const bytes)
{
	if (bytes > _accounted)
		throw PlanError ("accounted memory was released past zero");
	_accounted -= bytes;
} // SortIterator::releaseAccounted

void SortIterator::requireCharge (uint64_t const bytes, char const * const problem)
{
	if (bytes != 0  &&  ! charge (bytes))
		throw PlanError (problem);
} // SortIterator::requireCharge

uint64_t SortIterator::memoryBudget () const
{
	return (uint64_t) MEMORY_SIZE;
} // SortIterator::memoryBudget

static char const * const kSpillProblem =
		"minimum spill working set does not fit in MEMORY_SIZE";
static char const * const kMergeProblem =
		"minimum merge working set does not fit in MEMORY_SIZE";
static char const * const kRecordProblem =
		"a record does not fit in MEMORY_SIZE";

static uint64_t stringHeapBytes (std::string const & text)
{
	char const * const data = text.data ();
	char const * const object = reinterpret_cast <char const *> (& text);
	if (data >= object  &&  data < object + sizeof text)
		return 0;
	return (uint64_t) text.capacity () + 1;
} // stringHeapBytes

static uint64_t writerCost ()
{
	return (uint64_t) sizeof (RunWriter) + (uint64_t) HDD_PAGE_SIZE;
} // writerCost

// libc++ alternate little-endian recommendation for a string of exactly n
// characters: align the allocation to 8 and keep the terminator. This is the
// heap size, capacity() + 1, not a measurement from one process.
static uint64_t recommendedStringHeap (size_t const n)
{
	size_t const minCap = 23;
	if (n < minCap)
		return 0;
	if (n > ~(size_t) 0 - 8)
		return ~(uint64_t) 0;
	size_t const boundary = 8;
	size_t guess = (n + 1 + (boundary - 1)) & ~(size_t) (boundary - 1);
	if (guess == 0)
		return ~(uint64_t) 0;
	guess -= 1;
	if (guess == minCap)
		guess += 1;
	if (guess == ~(size_t) 0)
		return ~(uint64_t) 0;
	return (uint64_t) guess + 1;
} // recommendedStringHeap

// Heap bytes of assigning the mkdtemp path onto a default string. A short
// string grows to max(length, 2 * capacity()) and then uses the recommendation
// above. The XXXXXX substitution does not change the length.
static uint64_t plannedDirectoryHeap ()
{
	char tmpl [256];
	int const wrote = formatTempDirectory (tmpl, sizeof tmpl);
	if (wrote < 0  ||  (size_t) wrote >= sizeof tmpl)
		return ~(uint64_t) 0;
	std::string const empty;
	size_t const shortCap = empty.capacity ();
	size_t const length = (size_t) wrote;
	if (length <= shortCap)
		return 0;
	if (shortCap > (~(size_t) 0) / 2)
		return ~(uint64_t) 0;
	size_t const doubled = shortCap * 2;
	size_t const request = length > doubled ? length : doubled;
	return recommendedStringHeap (request);
} // plannedDirectoryHeap

static uint64_t readerCost ()
{
	return (uint64_t) sizeof (RunReader) + (uint64_t) HDD_PAGE_SIZE;
} // readerCost

static void formatLeaf (char * const buf, size_t const n,
		std::string const & dir, char const * const leaf)
{
	int const wrote = snprintf (buf, n, "%s/%s", dir.c_str (), leaf);
	if (wrote < 0  ||  (size_t) wrote >= n)
		throw PlanError ("cannot create sort temporary directory");
} // formatLeaf

static void formatRun (char * const buf, size_t const n,
		std::string const & dir, uint64_t const seq)
{
	int const wrote = snprintf (buf, n, "%s/run-%llu.bin",
			dir.c_str (), (unsigned long long) seq);
	if (wrote < 0  ||  (size_t) wrote >= n)
		throw PlanError ("cannot create sort temporary directory");
} // formatRun

static void validateTierRun(char const *path,DiskRun const &run,RunReader const &reader)
{
    struct stat st;
    if(stat(path,&st)!=0) throw PlanError("cannot stat storage tier run");
    if(st.st_size<0 || (uint64_t)st.st_size!=run.bytes || reader.rowCount()!=run.rows ||
       reader.tsv()!=(run.tsv!=0) || reader.fixedSize()!=run.fixedSize || reader.columns()!=run.columns)
        throw PlanError("corrupt storage tier run metadata");
}

static void putRaw (FILE * const file, void const * const data, size_t const n,
		uint64_t & bytes)
{
	if (n == 0)
		return;
	if (fwrite (data, 1, n, file) != n)
		throw PlanError ("cannot write run");
	bytes += (uint64_t) n;
} // putRaw

static void putU32m (FILE * const file, uint32_t const value, uint64_t & bytes)
{
	unsigned char raw [4];
	raw [0] = (unsigned char) (value & 0xff);
	raw [1] = (unsigned char) ((value >> 8) & 0xff);
	raw [2] = (unsigned char) ((value >> 16) & 0xff);
	raw [3] = (unsigned char) ((value >> 24) & 0xff);
	putRaw (file, raw, 4, bytes);
} // putU32m

static void putU64m (FILE * const file, uint64_t const value, uint64_t & bytes)
{
	unsigned char raw [8];
	for (int i = 0;  i < 8;  ++ i)
		raw [i] = (unsigned char) ((value >> (8 * i)) & 0xff);
	putRaw (file, raw, 8, bytes);
} // putU64m

static uint32_t loadU32 (unsigned char const * const raw)
{
	return (uint32_t) raw [0]
			| ((uint32_t) raw [1] << 8)
			| ((uint32_t) raw [2] << 16)
			| ((uint32_t) raw [3] << 24);
} // loadU32

static uint64_t loadU64 (unsigned char const * const raw)
{
	uint64_t value = 0;
	for (int i = 0;  i < 8;  ++ i)
		value |= (uint64_t) raw [i] << (8 * i);
	return value;
} // loadU64

// Stack buffer for the FILE. fclose happens before this object dies, so the
// buffer is not used after it is gone. Destructor close does not throw.
class ManifestFile
{
public:
	ManifestFile (char const * const path, bool const writing, bool tiered=false)
		: _file (NULL), _bytes (0), _writing (writing), _tiered(tiered)
	{
		_file = fopen (path, writing ? "w+b" : "rb");
		if (_file == NULL)
			throw PlanError (writing ? "cannot write run" : "cannot read run");
		if (setvbuf (_file, _buffer, _IOFBF, sizeof _buffer) != 0)
		{
			fclose (_file);
			_file = NULL;
			throw PlanError (writing ? "cannot write run" : "cannot read run");
		}
	}
	~ManifestFile ()
	{
		if (_file != NULL)
		{
			fclose (_file);
			_file = NULL;
		}
	}
	void closeOk ()
	{
		if (_file == NULL)
			return;
		if (_writing  &&  fflush (_file) != 0)
		{
			fclose (_file);
			_file = NULL;
			throw PlanError ("cannot write run");
		}
		if (fclose (_file) != 0)
		{
			_file = NULL;
			throw PlanError (_writing ? "cannot write run" : "cannot read run");
		}
		_file = NULL;
	}
	uint64_t bytes () const { return _bytes; }
	void write (DiskRun const & run)
	{
		putU64m (_file, run.seq, _bytes);
		putU64m (_file, run.order, _bytes);
		putU64m (_file, run.rows, _bytes);
		putU32m (_file, run.fixedSize, _bytes);
		putU32m (_file, run.columns, _bytes);
		putU32m (_file, run.tsv | (_tiered ? run.tier<<1 : 0), _bytes);
        if(_tiered) putU64m(_file,run.bytes,_bytes);
	}
	bool read (DiskRun & run)
	{
		unsigned char raw [44];
        size_t const length=_tiered?44:36;
		size_t const got = fread (raw, 1, length, _file);
		_bytes += (uint64_t) got;
		if (got == 0)
		{
			if (ferror (_file))
				throw PlanError ("cannot read run");
			return false;
		}
		if (got != length)
			throw PlanError ("truncated run");
		run.seq = loadU64 (raw);
		run.order = loadU64 (raw + 8);
		run.rows = loadU64 (raw + 16);
		run.fixedSize = loadU32 (raw + 24);
		uint32_t cols=loadU32(raw+28), flags=loadU32(raw+32);
        if(cols>0x3fffffff || flags>(uint32_t)(_tiered?3:1)) throw PlanError("corrupt run manifest");
        run.columns=cols; run.tsv=flags&1; run.tier=_tiered?(flags>>1):0;
        run.bytes=_tiered?loadU64(raw+36):0;
		return true;
	}
private:
	FILE * _file;
	char _buffer [256];
	uint64_t _bytes;
	bool _writing;
    bool _tiered;
}; // class ManifestFile

static void appendManifest (TempSpace & temps, DiskRun const & run, uint64_t & written)
{
	char path [512];
	formatLeaf (path, sizeof path, temps.directory (), "manifest.bin");
	FILE * const file = fopen (path, "ab");
	if (file == NULL)
		throw PlanError ("cannot write run");
	char buffer [256];
	if (setvbuf (file, buffer, _IOFBF, sizeof buffer) != 0)
	{
		fclose (file);
		throw PlanError ("cannot write run");
	}
	uint64_t bytes = 0;
	bool closed = false;
	try
	{
		putU64m (file, run.seq, bytes);
		putU64m (file, run.order, bytes);
		putU64m (file, run.rows, bytes);
		putU32m (file, run.fixedSize, bytes);
		putU32m (file, run.columns, bytes);
		putU32m (file, run.tsv | (temps.tiered()?run.tier<<1:0), bytes);
        if(temps.tiered()) putU64m(file,run.bytes,bytes);
		if (fflush (file) != 0)
			throw PlanError ("cannot write run");
		if (fclose (file) != 0)
		{
			closed = true;
			throw PlanError ("cannot write run");
		}
		closed = true;
	}
	catch (...)
	{
		if ( ! closed)
			fclose (file);
		throw;
	}
	written += bytes;
} // appendManifest

static uint64_t countManifest (TempSpace const & temps, uint64_t & readBytes)
{
	char path [512];
	formatLeaf (path, sizeof path, temps.directory (), "manifest.bin");
	ManifestFile in (path, false, temps.tiered());
	uint64_t count = 0;
	DiskRun run;
	while (in.read (run))
		++ count;
	readBytes += in.bytes ();
	in.closeOk ();
	return count;
} // countManifest

bool SortIterator::fitsAt (uint64_t const base, uint64_t const extra) const
{
	if (extra > (uint64_t) MEMORY_SIZE  ||  base > (uint64_t) MEMORY_SIZE)
		return false;
	return base <= (uint64_t) MEMORY_SIZE - extra;
} // SortIterator::fitsAt

// Upper bound used only when a source did not report per-column heaps.
// Every string heap is charged to the key. That is exact when every column
// is a key or nothing is on the heap. It is not a refusal of a row whose
// columns were measured: a long non-key value must not be treated as key state.
static void projectTsv (int inputColumns, size_t const keyCols, uint64_t const rowBytes,
		uint64_t & keyBytes, uint64_t & outputBytes)
{
	uint64_t const field = (uint64_t) sizeof (TsvField);
	uint64_t const record = (uint64_t) sizeof (Record);
	if (inputColumns < (int) keyCols)
		inputColumns = (int) keyCols;
	if (inputColumns < 1)
		inputColumns = 1;
	keyBytes = ~(uint64_t) 0;
	outputBytes = ~(uint64_t) 0;
	if ((uint64_t) inputColumns > ~(uint64_t) 0 / field)
		return;
	if (keyCols > ~(uint64_t) 0 / field)
		return;
	uint64_t const prefix = record + (uint64_t) inputColumns * field;
	uint64_t heap = 0;
	if (rowBytes > prefix)
		heap = rowBytes - prefix;
	uint64_t const keyObjects = record + (uint64_t) keyCols * field;
	if (heap > ~(uint64_t) 0 - keyObjects)
		return;
	keyBytes = keyObjects + heap;
	if (keyBytes > ~(uint64_t) 0 - field)
		return;
	outputBytes = keyBytes + field;
} // projectTsv

// A fixed record's payload becomes one TSV string. The count field is short.
static void projectFixed (uint64_t const rowBytes, uint64_t & keyBytes,
		uint64_t & outputBytes)
{
	uint64_t const record = (uint64_t) sizeof (Record);
	uint64_t const field = (uint64_t) sizeof (TsvField);
	size_t width = 0;
	if (rowBytes > record)
	{
		uint64_t const payload = rowBytes - record;
		width = payload > (uint64_t) ~(size_t) 0 ? ~(size_t) 0 : (size_t) payload;
	}
	keyBytes = Record::plannedTsvBytes (1, & width, NULL);
	if (keyBytes > ~(uint64_t) 0 - field)
		outputBytes = ~(uint64_t) 0;
	else
		outputBytes = keyBytes + field;
} // projectFixed

static void upperCountSizes (int const inputColumns, size_t const keyCols,
		uint64_t const rowBytes, int const tsvKind,
		uint64_t & keyBytes, uint64_t & outputBytes)
{
	uint64_t tsvKey = 0;
	uint64_t tsvOutput = 0;
	uint64_t fixedKey = 0;
	uint64_t fixedOutput = 0;
	projectTsv (inputColumns, keyCols, rowBytes, tsvKey, tsvOutput);
	projectFixed (rowBytes, fixedKey, fixedOutput);
	bool const useFixed = tsvKind == 0
			||  (tsvKind < 0  &&  (fixedKey > tsvKey
					||  (fixedKey == tsvKey  &&  fixedOutput > tsvOutput)));
	if (useFixed)
	{
		keyBytes = fixedKey;
		outputBytes = fixedOutput;
		return;
	}
	keyBytes = tsvKey;
	outputBytes = tsvOutput;
} // upperCountSizes

// Key and output from the columns that were actually measured. Only key
// columns contribute string heap. False when the preview did not name them.
static bool exactFromPreview (std::vector<int> const & keys, RowPreview const & row,
		uint64_t & keyBytes, uint64_t & outputBytes)
{
	keyBytes = ~(uint64_t) 0;
	outputBytes = ~(uint64_t) 0;
	if ( ! row.heapsKnown  ||  ! row.layoutKnown)
		return false;
	if ( ! row.tsv)
	{
		projectFixed (row.bytes, keyBytes, outputBytes);
		return keyBytes != ~(uint64_t) 0;
	}
	uint64_t const field = (uint64_t) sizeof (TsvField);
	if (keys.size () > ~(uint64_t) 0 / field)
		return false;
	uint64_t heap = 0;
	for (size_t i = 0;  i < keys.size ();  ++ i)
	{
		int const column = keys [i];
		if (column < 0  ||  column >= row.columns  ||  row.columnHeap == NULL)
			return false;
		uint64_t const columnHeap = row.columnHeap [column];
		if (columnHeap > ~(uint64_t) 0 - heap)
			return false;
		heap += columnHeap;
	}
	uint64_t const objects = (uint64_t) sizeof (Record) + (uint64_t) keys.size () * field;
	if (heap > ~(uint64_t) 0 - objects)
		return false;
	keyBytes = objects + heap;
	if (keyBytes > ~(uint64_t) 0 - field)
		return false;
	outputBytes = keyBytes + field;
	return true;
} // exactFromPreview

static bool exactFromPeek (std::vector<int> const & keys, InputPeek const & peek,
		uint64_t & keyBytes, uint64_t & outputBytes)
{
	RowPreview row;
	row.bytes = peek.bytes;
	row.columnHeap = peek.columnHeap;
	row.columns = peek.columns;
	row.heapsKnown = peek.heapsKnown;
	row.layoutKnown = peek.layoutKnown;
	row.tsv = peek.tsv;
	return exactFromPreview (keys, row, keyBytes, outputBytes);
} // exactFromPeek

// base is the resident set after the pointer buffer has grown and after the
// auxiliary array has been released: every row still charged, plus the
// pointer buffer. Opening the first group copies one key while those rows
// are live. The first group change deletes one consumed row, then builds
// the output beside the key that is still live. The next key is allocated
// only after that key is released, so the two keys are not added. The
// current raw row is already inside base. The writer is a different moment.
bool SortIterator::countFinishFits (uint64_t const base, uint64_t const minRow,
		uint64_t const maxKey, uint64_t const maxOutput) const
{
	if (_plan->_mode != COUNT  ||  maxKey == 0)
		return true;
	if ( ! fitsAt (base, maxKey))
		return false;
	if (minRow > base)
		return false;
	uint64_t const held = base - minRow;
	if (maxKey > ~(uint64_t) 0 - maxOutput)
		return false;
	return fitsAt (held, maxKey + maxOutput);
} // SortIterator::countFinishFits

// base is the accounted total as if the record being considered is already
// charged and the pointer buffer is still its current allocation. Growth
// overlap, the auxiliary array, and the spill writer are checked as separate
// moments, because those buffers are not live together. The directory path
// is allocated on the first spill, after the auxiliary array is released and
// before the writer, and it stays live with the writer. COUNT then asks
// whether the post-sort resident set, base plus the pointer growth, can
// finish the aggregation. That check does not add the auxiliary array or
// the writer, and it does not scan the batch: min, max key, and max output
// are the committed metadata plus this incoming row only.
bool SortIterator::canAdd (Batch const & batch, uint64_t const base,
		bool const withWriter, uint64_t const incoming, bool projectionKnown,
		uint64_t incomingKey, uint64_t incomingOutput) const
{
	size_t const oldCap = batch.rows.capacity ();
	size_t const newCount = batch.rows.size () + 1;
	size_t const newCap = growCap (oldCap, newCount);
	uint64_t const overlap = (newCap > oldCap)
			? (uint64_t) newCap * (uint64_t) sizeof (Record *) : 0;
	uint64_t const delta = (newCap > oldCap)
			? (uint64_t) (newCap - oldCap) * (uint64_t) sizeof (Record *) : 0;
	uint64_t const sortExtra = delta + auxiliaryBytes (newCount);
	if (overlap != 0  &&  ! fitsAt (base, overlap))
		return false;
	if ( ! fitsAt (base, sortExtra))
		return false;
	if (withWriter)
	{
		uint64_t const reserved = directoryReserve ();
		if (reserved > (uint64_t) MEMORY_SIZE)
			return false;
		uint64_t const writeExtra = delta + writerCost () + reserved;
		if (writeExtra < reserved  ||  ! fitsAt (base, writeExtra))
			return false;
	}
	if (_plan->_mode != COUNT)
		return true;
	bool overflow = false;
	uint64_t const resident = addSaturating (base, delta, overflow);
	if (overflow)
		return false;
	if (incoming == 0  &&  ! batch.any)
		return true;
	int const columns = _plan->_input->columnCount ();
	bool const projectionMissing = incoming != 0  &&  ! projectionKnown;
	// A partial key can be smaller than the row heap. All-key rows cannot.
	bool const partialKey = columns > 0
			&&  (size_t) columns > _plan->_keys.size ();
	if (projectionMissing)
	{
		int kind = batch.tsvKind;
		if (kind < 0  &&  columns != 1)
			kind = 1;
		upperCountSizes (columns, _plan->_keys.size (), incoming, kind,
				incomingKey, incomingOutput);
	}
	uint64_t minRow = batch.any ? batch.minRow : incoming;
	if (batch.any  &&  incoming != 0  &&  incoming < minRow)
		minRow = incoming;
	uint64_t maxKey = batch.maxKey;
	uint64_t maxOutput = batch.maxOutput;
	if (incoming != 0)
	{
		if (incomingKey > maxKey)
			maxKey = incomingKey;
		if (incomingOutput > maxOutput)
			maxOutput = incomingOutput;
	}
	if (countFinishFits (resident, minRow, maxKey, maxOutput))
		return true;
	// The bound charged every string heap to the key. Missing that bound
	// does not prove a partial key fails. The sort checks above already
	// accepted the record, so the caller loads it and measures the real
	// projection. Batch metadata is still updated only when that row is
	// committed. An all-key bound is exact and stays a refusal.
	if (projectionMissing  &&  partialKey)
		return true;
	return false;
} // SortIterator::canAdd

bool SortIterator::incomingFits (Batch const & batch, uint64_t const bytes,
		bool const withWriter, bool const projectionKnown,
		uint64_t const incomingKey, uint64_t const incomingOutput) const
{
	bool overflow = false;
	uint64_t const base = addSaturating (_accounted, bytes, overflow);
	if (overflow)
		return false;
	return canAdd (batch, base, withWriter, bytes, projectionKnown,
			incomingKey, incomingOutput);
} // SortIterator::incomingFits

uint64_t SortIterator::maxIncoming (Batch const & batch, bool const withWriter) const
{
	if (_accounted > (uint64_t) MEMORY_SIZE)
		return 0;
	uint64_t lo = 0;
	uint64_t hi = (uint64_t) MEMORY_SIZE - _accounted;
	uint64_t best = 0;
	bool any = false;
	while (lo <= hi)
	{
		uint64_t const mid = lo + (hi - lo) / 2;
		if (incomingFits (batch, mid, withWriter))
		{
			best = mid;
			any = true;
			if (mid == hi)
				break;
			lo = mid + 1;
		}
		else
		{
			if (mid == 0)
				break;
			hi = mid - 1;
		}
	}
	if ( ! any)
		return 0;
	return best;
} // SortIterator::maxIncoming

namespace
{

struct Forecast
{
	uint64_t accounted;
	uint64_t minRow;
	uint64_t maxRow;
	uint64_t maxKey;
	uint64_t maxOutput;
	size_t count;
	size_t cap;
	int inputColumns;
	int tsvKind;
	std::vector<int> const * keys;
	bool anyRow;
	bool fits;
	// True when a partial key contributed only the all-heap bound.
	bool boundOnly;
}; // struct Forecast

static bool forecastFits (uint64_t const base, uint64_t const extra)
{
	if (extra > (uint64_t) MEMORY_SIZE  ||  base > (uint64_t) MEMORY_SIZE)
		return false;
	return base <= (uint64_t) MEMORY_SIZE - extra;
} // forecastFits

static bool forecastAccept (RowPreview const & row, void * const arg)
{
	Forecast * const forecast = static_cast <Forecast *> (arg);
	uint64_t const bytes = row.bytes;
	bool overflow = false;
	uint64_t const base = addSaturating (forecast->accounted, bytes, overflow);
	size_t const newCount = forecast->count + 1;
	size_t const newCap = growCap (forecast->cap, newCount);
	uint64_t const overlap = (newCap > forecast->cap)
			? (uint64_t) newCap * (uint64_t) sizeof (Record *) : 0;
	uint64_t const delta = (newCap > forecast->cap)
			? (uint64_t) (newCap - forecast->cap) * (uint64_t) sizeof (Record *) : 0;
	uint64_t const sortExtra = delta + auxiliaryBytes (newCount);
	if (overflow
			||  (overlap != 0  &&  ! forecastFits (base, overlap))
			||  ! forecastFits (base, sortExtra))
	{
		forecast->fits = false;
		return false;
	}
	if (newCap > forecast->cap)
	{
		forecast->accounted += (uint64_t) newCap * (uint64_t) sizeof (Record *);
		if (forecast->cap > 0)
			forecast->accounted -= (uint64_t) forecast->cap * (uint64_t) sizeof (Record *);
		forecast->cap = newCap;
	}
	forecast->accounted += bytes;
	forecast->count = newCount;
	uint64_t key = 0;
	uint64_t output = 0;
	bool exact = false;
	if (forecast->keys != NULL)
		exact = exactFromPreview (* forecast->keys, row, key, output);
	if ( ! exact)
	{
		int kind = row.layoutKnown ? (row.tsv ? 1 : 0) : forecast->tsvKind;
		size_t const keyCount = forecast->keys == NULL ? 0 : forecast->keys->size ();
		upperCountSizes (forecast->inputColumns, keyCount, bytes, kind, key, output);
		// A partial key may be smaller than this bound. A bound that already
		// fits is safe to keep. A bound that misses does not prove the key
		// misses, and it must not be used to drop the writer.
		bool const partial = forecast->inputColumns > 0
				&&  (size_t) forecast->inputColumns > keyCount;
		bool const boundMisses = key > (uint64_t) MEMORY_SIZE
				||  forecast->accounted > (uint64_t) MEMORY_SIZE
				||  (key <= (uint64_t) MEMORY_SIZE
						&&  forecast->accounted > (uint64_t) MEMORY_SIZE - key);
		if (partial  &&  boundMisses)
			forecast->boundOnly = true;
	}
	if ( ! forecast->anyRow  ||  bytes < forecast->minRow)
		forecast->minRow = bytes;
	if ( ! forecast->anyRow  ||  bytes > forecast->maxRow)
		forecast->maxRow = bytes;
	if ( ! forecast->anyRow  ||  key > forecast->maxKey)
		forecast->maxKey = key;
	if ( ! forecast->anyRow  ||  output > forecast->maxOutput)
		forecast->maxOutput = output;
	forecast->anyRow = true;
	return true;
} // forecastAccept

} // namespace

bool SortIterator::unreadFits (Batch const & batch, Iterator * const source)
{
	Forecast forecast;
	forecast.accounted = _accounted;
	forecast.minRow = batch.minRow;
	forecast.maxRow = batch.maxRow;
	forecast.maxKey = batch.maxKey;
	forecast.maxOutput = batch.maxOutput;
	forecast.count = batch.rows.size ();
	forecast.cap = batch.rows.capacity ();
	forecast.inputColumns = _plan->_input->columnCount ();
	forecast.tsvKind = batch.tsvKind;
	forecast.keys = & _plan->_keys;
	forecast.anyRow = batch.any;
	forecast.fits = true;
	forecast.boundOnly = false;
	bool walked = false;
	{
		// Counting line lengths allocates nothing the sort keeps. Phase 0
		// does not adopt those temporaries. The walk is one pass. The
		// committed batch is already summarized and is not scanned again.
		ChildPhase const phase (0);
		walked = source->forEachRemainingSize (forecastAccept, & forecast);
		(void) phase;
	}
	if ( ! walked  ||  ! forecast.fits)
		return false;
	// forecast.accounted is the rows and the final pointer buffer. The
	// auxiliary array was only a side check and is not part of this total.
	// A partial-key bound that misses is not proof the key misses. The
	// records themselves fit, so the caller may drop the writer and measure
	// each key after the row is loaded. A bound that fits is exact enough.
	if (forecast.boundOnly)
		return true;
	return countFinishFits (forecast.accounted, forecast.minRow, forecast.maxKey,
			forecast.maxOutput);
} // SortIterator::unreadFits

bool SortIterator::spillFits (Batch const & batch) const
{
	// sortRows releases its auxiliary array before the directory and the
	// writer exist. The directory string then stays live beside the writer.
	// After noteDirectory charges it, the ledger already holds those bytes.
	uint64_t const aux = auxiliaryBytes (batch.rows.size ());
	uint64_t const reserved = directoryReserve ();
	if (reserved > (uint64_t) MEMORY_SIZE)
		return false;
	uint64_t const writer = writerCost () + reserved;
	if (writer < reserved)
		return false;
	uint64_t const need = aux > writer ? aux : writer;
	return fitsAt (_accounted, need);
} // SortIterator::spillFits

size_t SortIterator::spillablePrefix (Batch const & batch) const
{
	if (batch.rows.empty ())
		return 0;
	uint64_t const reserved = directoryReserve ();
	if (reserved > (uint64_t) MEMORY_SIZE)
		return 0;
	uint64_t const writer = writerCost () + reserved;
	if (writer < reserved  ||  ! fitsAt (_accounted, writer))
		return 0;
	size_t best = 0;
	size_t lo = 1;
	size_t hi = batch.rows.size ();
	while (lo <= hi)
	{
		size_t const mid = lo + (hi - lo) / 2;
		uint64_t const aux = auxiliaryBytes (mid);
		uint64_t const need = aux > writer ? aux : writer;
		if (fitsAt (_accounted, need))
		{
			best = mid;
			lo = mid + 1;
		}
		else
			hi = mid - 1;
	}
	return best;
} // SortIterator::spillablePrefix

uint64_t SortIterator::directoryReserve () const
{
	if (_dirNoted)
		return 0;
	return _tiers ? _tiers->directoryBytes() : plannedDirectoryHeap ();
} // SortIterator::directoryReserve

void SortIterator::commitRow (Batch & batch, Record * const row, uint64_t & seen)
{
	if (batch.rows.empty ())
		batch.order = seen;
	size_t const oldCap = batch.rows.capacity ();
	size_t const need = batch.rows.size () + 1;
	size_t const newCap = growCap (oldCap, need);
	if (newCap > oldCap)
	{
		uint64_t const fresh = (uint64_t) newCap * (uint64_t) sizeof (Record *);
		requireCharge (fresh, kSpillProblem);
		try
		{
			batch.rows.reserve (newCap);
		}
		catch (...)
		{
			releaseAccounted (fresh);
			throw;
		}
		uint64_t actual = (uint64_t) batch.rows.capacity ()
				* (uint64_t) sizeof (Record *);
		if (actual > fresh)
		{
			requireCharge (actual - fresh, kSpillProblem);
		}
		else
			actual = fresh;
		if (oldCap > 0)
			releaseAccounted ((uint64_t) oldCap * (uint64_t) sizeof (Record *));
		batch.pointerBytes = actual;
		++ g_loadPointerReallocs;
	}
	batch.rows.push_back (row);
	uint64_t const bytes = (uint64_t) row->accountedBytes ();
	batch.recordBytes += bytes;
	if (_plan->_mode == COUNT)
	{
		uint64_t key = 0;
		uint64_t output = 0;
		row->countProjection (_plan->_keys, key, output);
		batch.note (bytes, row->isTsv () ? 1 : 0, key, output);
	}
	++ seen;
} // SortIterator::commitRow

void SortIterator::noteDirectory (TempSpace const & temps)
{
	if (_dirNoted)
		return;
	uint64_t const bytes = _tiers ? _tiers->directoryBytes() : stringHeapBytes (temps.directory ());
	requireCharge (bytes, kSpillProblem);
	_dirAccounted = bytes;
	_dirNoted = true;
} // SortIterator::noteDirectory

void SortIterator::releasePointerBuffer (Batch & batch)
{
	uint64_t const held = batch.pointerBytes;
	{
		std::vector<Record *> trash;
		batch.rows.swap (trash);
	}
	if (held != 0)
		releaseAccounted (held);
	batch.pointerBytes = 0;
	batch.forgetRows ();
} // SortIterator::releasePointerBuffer

void SortIterator::noteInitialRun (uint64_t const rows, uint64_t const bytes)
{
	_initialDiskRows += rows;
	_initialDiskBytes += bytes;
	if (rows < _initialMinRows)
		_initialMinRows = rows;
	if (rows > _initialMaxRows)
		_initialMaxRows = rows;
	if (bytes < _initialMinBytes)
		_initialMinBytes = bytes;
	if (bytes > _initialMaxBytes)
		_initialMaxBytes = bytes;
} // SortIterator::noteInitialRun

static uint64_t diskFanIn (uint64_t const accounted, uint64_t const giveBack,
		bool const residentLeaf, uint64_t const maxRecord, SortMode const mode, bool tiered);

size_t SortIterator::spillChunk (Batch const & batch, uint64_t const incoming,
		uint64_t const openRuns) const
{
	if (batch.rows.empty ())
		return 0;
	// A later spill must not repeat the first handful of rows. That
	// multiplies runs until the final stream cannot open them. Spill the
	// shortest prefix that leaves a tail the final stream can merge with
	// every run already written, plus this new one.
	if (openRuns > 0)
	{
		uint64_t const runsAfter = openRuns + 1;
		uint64_t freed = 0;
		size_t count = 0;
		for (;  count < batch.rows.size ();  ++ count)
		{
			uint64_t const left = freed > _accounted ? 0 : _accounted - freed;
			if (diskFanIn (left, 0, true, incoming, _plan->_mode, _tiers!=NULL) >= runsAfter)
				break;
			freed += (uint64_t) batch.rows [count]->accountedBytes ();
		}
		// count == 0 means the runs already fit. The incoming row is what
		// does not, so fall through and free only that gap.
		if (count > 0)
			return count;
	}
	uint64_t const room = maxIncoming (batch, true);
	uint64_t deficit = incoming > room ? incoming - room : 0;
	if (deficit == 0)
		deficit = (uint64_t) batch.rows [0]->accountedBytes ();
	// The writer used to spill this prefix is released before the final
	// stream opens one reader. Keep only the rows that still fit beside
	// that reader. A fixed tail of eight rows is not that quantity.
	// `incoming` is the row loaded from the run. A second copy is live
	// while the next disk row is charged and the current one is not yet
	// released.
	uint64_t const stream = readerCost ()
			+ (uint64_t) sizeof (SortExternal)
			+ 2u * (uint64_t) sizeof (Cursor)
			+ 8u * (uint64_t) sizeof (int)
			+ (uint64_t) sizeof (DiskRun)
			+ incoming + incoming;
	uint64_t target = deficit;
	// One extra row for the disk handoff, and one so a later row in this
	// same batch cannot refill the budget up to the byte.
	if (incoming > ~(uint64_t) 0 / 4  ||  target > ~(uint64_t) 0 - incoming * 2)
		target = ~(uint64_t) 0;
	else
		target += incoming * 2;
	if (_accounted > (uint64_t) MEMORY_SIZE
			||  incoming > (uint64_t) MEMORY_SIZE - _accounted
			||  stream > (uint64_t) MEMORY_SIZE - _accounted - incoming)
	{
		uint64_t const used = _accounted + incoming + stream;
		if (used > (uint64_t) MEMORY_SIZE  &&  used - (uint64_t) MEMORY_SIZE > target)
			target = used - (uint64_t) MEMORY_SIZE;
	}
	size_t count = 0;
	uint64_t freed = 0;
	while (count < batch.rows.size ()  &&  freed < target)
	{
		freed += (uint64_t) batch.rows [count]->accountedBytes ();
		++ count;
	}
	if (count == 0)
		count = 1;
	return count;
} // SortIterator::spillChunk

void SortIterator::spillPrefix (Batch & batch, TempSpace & temps, size_t const count)
{
	if (count == 0  ||  batch.rows.empty ())
		return;
	if (count >= batch.rows.size ())
	{
		spillBatch (batch, temps);
		return;
	}

	sortRows (batch.rows, count);
	bool const tsv = batch.rows [0]->isTsv ();
	uint32_t const fixed = tsv ? 0 : (uint32_t) batch.rows [0]->size ();
	uint32_t const columns = (uint32_t) batch.rows [0]->columns ();
    if(columns>0x3fffffff) throw PlanError("run schema too wide");
    if(_tiers && !_dirNoted) noteDirectory(temps);
    uint64_t const seq = temps.nextSeq ();
	noteDirectory (temps);
    uint64_t expected=0;
    if(_tiers) {
        expected=32;
        for(size_t i=0;i<count;++i) expected=tierAdd(expected,tierSerializedRow(*batch.rows[i]));
    }
    TierReservation reservation(_tiers,expected,seq,false,count);
	requireCharge (writerCost (), kSpillProblem);
	char path [512];
	formatRun (path, sizeof path, temps.runDirectory(reservation.tier), seq);
	RunWriter * writer = NULL;
	uint64_t recordSum = 0;
	try
	{
		writer = new RunWriter (path, tsv, fixed, columns);
        if(_tiers) TIER_EVENT(4,reservation.tier,seq,path,expected);
		for (size_t i = 0;  i < count;  ++ i)
		{
			writer->write (* batch.rows [i]);
			recordSum += (uint64_t) batch.rows [i]->accountedBytes ();
		}
		if(_tiers) TIER_EVENT(5,reservation.tier,seq,path,expected);
        writer->finish ();
		uint64_t const serial = writer->bytesWritten ();
		uint64_t const raw = writer->fwriteBytes ();
        reservation.commit(raw);
		_bytesWritten += raw;
		_fwriteBytes += raw;
		_runDataWrite += serial;
		delete writer;
		writer = NULL;
		releaseAccounted (writerCost ());
		noteInitialRun ((uint64_t) count, serial);
	}
	catch (...)
	{
		delete writer;
		releaseAccounted (writerCost ());
		throw;
	}

	DiskRun meta;
	meta.seq = seq;
    meta.tier=reservation.tier; meta.bytes=expected;
	meta.order = batch.order;
	meta.rows = (uint64_t) count;
	meta.fixedSize = fixed;
	meta.columns = columns;
	meta.tsv = tsv ? 1u : 0u;
	uint64_t const manifestBefore = _bytesWritten;
	appendManifest (temps, meta, _bytesWritten);
	_manifestWrite += _bytesWritten - manifestBefore;
	++ _initialRuns;

	for (size_t i = 0;  i < count;  ++ i)
	{
		releaseAccounted ((uint64_t) batch.rows [i]->accountedBytes ());
		delete batch.rows [i];
		batch.rows [i] = NULL;
	}
	batch.rows.erase (batch.rows.begin (), batch.rows.begin () + (std::ptrdiff_t) count);
	if (batch.recordBytes >= recordSum)
		batch.recordBytes -= recordSum;
	batch.order += (uint64_t) count;
	if (batch.rows.empty ())
		batch.forgetRows ();
	else if (_plan->_mode == COUNT)
	{
		batch.any = false;
		batch.minRow = 0;
		batch.maxRow = 0;
		batch.maxKey = 0;
		batch.maxOutput = 0;
		for (size_t i = 0;  i < batch.rows.size ();  ++ i)
		{
			uint64_t keyBytes = 0;
			uint64_t outputBytes = 0;
			batch.rows [i]->countProjection (_plan->_keys, keyBytes, outputBytes);
			batch.note ((uint64_t) batch.rows [i]->accountedBytes (),
					batch.rows [i]->isTsv () ? 1 : 0, keyBytes, outputBytes);
		}
	}
} // SortIterator::spillPrefix

void SortIterator::adoptResident (Batch & batch)
{
	if (batch.rows.empty ())
		return;
	sortRows (batch.rows);
	_residentOrder = batch.order;
	_residentRows = (uint64_t) batch.rows.size ();
	_residentBytes = 0;
	for (size_t i = 0;  i < batch.rows.size ();  ++ i)
		_residentBytes += (uint64_t) batch.rows [i]->accountedBytes ();
	_residentPointerBytes = batch.pointerBytes;
	batch.pointerBytes = 0;
	_residentHold.swap (batch.rows);
	batch.forgetRows ();
	// Drop spare pointer capacity. It is not live with the final stream,
	// and leaving it charged makes one extra row look like it needs a run.
	if (_residentHold.capacity () > _residentHold.size ())
	{
		// Charge the tight buffer before it exists. Reserving first records
		// the overlap in the measured peak even when the charge does not fit.
		uint64_t const tightBytes = (uint64_t) _residentHold.size ()
				* (uint64_t) sizeof (Record *);
		if (tightBytes < _residentPointerBytes  &&  charge (tightBytes))
		{
			std::vector<Record *> tight;
			tight.reserve (_residentHold.size ());
			uint64_t const grown = (uint64_t) tight.capacity ()
					* (uint64_t) sizeof (Record *);
			if (grown > tightBytes  &&  ! charge (grown - tightBytes))
			{
				releaseAccounted (tightBytes);
			}
			else
			{
				for (size_t i = 0;  i < _residentHold.size ();  ++ i)
					tight.push_back (_residentHold [i]);
				_residentHold.swap (tight);
				releaseAccounted (_residentPointerBytes);
				_residentPointerBytes = (uint64_t) _residentHold.capacity ()
						* (uint64_t) sizeof (Record *);
				std::vector<Record *> dead;
				tight.swap (dead);
			}
		}
	}
} // SortIterator::adoptResident

void SortIterator::spillResidentPrefix (TempSpace & temps, size_t const count)
{
	if (count == 0  ||  _residentHold.empty ())
		return;
	Batch batch;
	batch.rows.swap (_residentHold);
	batch.pointerBytes = _residentPointerBytes;
	_residentPointerBytes = 0;
	batch.order = _residentOrder;
	batch.recordBytes = _residentBytes;
	spillPrefix (batch, temps, count);
	if (batch.rows.empty ())
	{
		_residentRows = 0;
		_residentBytes = 0;
		releasePointerBuffer (batch);
		return;
	}
	_residentHold.swap (batch.rows);
	_residentPointerBytes = batch.pointerBytes;
	_residentOrder = batch.order;
	_residentBytes = batch.recordBytes;
	_residentRows = (uint64_t) _residentHold.size ();
} // SortIterator::spillResidentPrefix

void SortIterator::spillBatch (Batch & batch, TempSpace & temps)
{
	if (batch.rows.empty ())
		return;
	sortRows (batch.rows);
	bool const tsv = batch.rows [0]->isTsv ();
	uint32_t const fixed = tsv ? 0 : (uint32_t) batch.rows [0]->size ();
	uint32_t const columns = (uint32_t) batch.rows [0]->columns ();
    if(columns>0x3fffffff) throw PlanError("run schema too wide");
    if(_tiers && !_dirNoted) noteDirectory(temps);
    uint64_t const seq = temps.nextSeq ();
	noteDirectory (temps);
    uint64_t expected=0;
    if(_tiers) {
        expected=32;
        for(size_t i=0;i<batch.rows.size ();++i) expected=tierAdd(expected,tierSerializedRow(*batch.rows[i]));
    }
    TierReservation reservation(_tiers,expected,seq,false,batch.rows.size ());
	requireCharge (writerCost (), kSpillProblem);
	char path [512];
	formatRun (path, sizeof path, temps.runDirectory(reservation.tier), seq);
	RunWriter * writer = NULL;
	try
	{
		writer = new RunWriter (path, tsv, fixed, columns);
        if(_tiers) TIER_EVENT(4,reservation.tier,seq,path,expected);
		for (size_t i = 0;  i < batch.rows.size ();  ++ i)
			writer->write (* batch.rows [i]);
		if(_tiers) TIER_EVENT(5,reservation.tier,seq,path,expected);
        writer->finish ();
		uint64_t const serial = writer->bytesWritten ();
		uint64_t const raw = writer->fwriteBytes ();
        reservation.commit(raw);
		_bytesWritten += raw;
		_fwriteBytes += raw;
		_runDataWrite += serial;
		delete writer;
		writer = NULL;
		releaseAccounted (writerCost ());
		noteInitialRun ((uint64_t) batch.rows.size (), serial);
	}
	catch (...)
	{
		delete writer;
		releaseAccounted (writerCost ());
		throw;
	}

	DiskRun meta;
	meta.seq = seq;
    meta.tier=reservation.tier; meta.bytes=expected;
	meta.order = batch.order;
	meta.rows = (uint64_t) batch.rows.size ();
	meta.fixedSize = fixed;
	meta.columns = columns;
	meta.tsv = tsv ? 1u : 0u;
	uint64_t const manifestBefore = _bytesWritten;
	appendManifest (temps, meta, _bytesWritten);
	_manifestWrite += _bytesWritten - manifestBefore;
	++ _initialRuns;

	for (size_t i = 0;  i < batch.rows.size ();  ++ i)
	{
		releaseAccounted ((uint64_t) batch.rows [i]->accountedBytes ());
		delete batch.rows [i];
		batch.rows [i] = NULL;
	}
	batch.rows.clear ();
	batch.forgetRows ();
} // SortIterator::spillBatch

uint64_t SortIterator::fanInFor (uint64_t const maxRecord) const
{
	// One open run allocates a reader object, its page, one record, one
	// cursor slot, one heap slot, and one manifest entry. The writer is a
	// single extra buffer for an intermediate pass. These are the sizes
	// later charged for real allocations, not a stand-in for them.
	// The tournament has up to two internal nodes per leaf once the leaf
	// array is rounded up to a power of two, so reserve four ints.
	uint64_t const per = (uint64_t) sizeof (Cursor) + 4u * (uint64_t) sizeof (int)
			+ readerCost () + maxRecord + (uint64_t) sizeof (DiskRun);
	// The run being advanced keeps its current record until the replacement
	// has been charged, so one extra record is live during that handoff.
	// DISTINCT keeps one extra row beside the final output. Intermediate
	// passes do not deduplicate, but reserving that row here keeps the
	// final fan-in inside the same budget.
	uint64_t const distinctHold = (_plan->_mode == DISTINCT) ? maxRecord : 0;
	// COUNT builds the output beside the raw row and the open key, releases
	// that key, then allocates the next key. The reserve is those three
	// records: the maxRecord below, plus one key and the output here.
	uint64_t const countHold = (_plan->_mode == COUNT) ? maxRecord + maxRecord + 64 : 0;
	uint64_t const fixed = writerCost () + maxRecord + distinctHold + countHold;
	if (per == 0  ||  _accounted > (uint64_t) MEMORY_SIZE)
		return 0;
	uint64_t const room = (uint64_t) MEMORY_SIZE - _accounted;
	if (room < fixed  ||  (room - fixed) < per)
		return 0;
	return (room - fixed) / per;
} // SortIterator::fanInFor

void SortIterator::mergeGroup (DiskRun const * const group, size_t const count,
		TempSpace & temps, DiskRun & produced)
{
	_countingMerge = true;
	if ((uint64_t) count > _fanIn)
		_fanIn = (uint64_t) count;

	uint64_t cursorCharge = (uint64_t) count * (uint64_t) sizeof (Cursor);
	requireCharge (cursorCharge, kMergeProblem);
	std::vector<Cursor> local;
	Tournament tree;
	uint64_t treeCharge = 0;
	bool writerCharged = false;
    RunWriter *writer=NULL;
    uint64_t expected=0,outputRows=0;
    if(_tiers) {
        expected=32;
        for(size_t i=0;i<count;++i) {
            if(group[i].bytes<32) throw PlanError("corrupt run manifest size");
            expected=tierAdd(expected,group[i].bytes-32);
            outputRows=tierAdd(outputRows,group[i].rows);
        }
    }
    // Declared before local readers/writer work so rollback runs after catch
    // closes them. No inputs are removed from quota before output commits.
    uint64_t const seq=temps.nextSeq();
    TierReservation reservation(_tiers,expected,seq,true,outputRows);
	try
	{
		local.reserve (count);
		if (local.capacity () > count)
		{
			uint64_t const extra = (uint64_t) (local.capacity () - count)
					* (uint64_t) sizeof (Cursor);
			requireCharge (extra, kMergeProblem);
			cursorCharge += extra;
		}
		local.resize (count);
		for (size_t g = 0;  g < count;  ++ g)
		{
			requireCharge (readerCost (), kMergeProblem);
			char path [512];
			formatRun (path, sizeof path, temps.runDirectory(group[g].tier), group [g].seq);
			try
			{
				if(_tiers) TIER_EVENT(7,group[g].tier,group[g].seq,path,group[g].bytes);
                local [g].reader = new RunReader (path);
			}
			catch (...)
			{
				releaseAccounted (readerCost ());
				throw;
			}
            if(_tiers) validateTierRun(path,group[g],*local[g].reader);
			local [g].order = group [g].order;
			local [g].row = local [g].reader->next ();
			if (local [g].row != NULL)
			{
				local [g].rowBytes = (uint64_t) local [g].row->accountedBytes ();
				if ( ! charge (local [g].rowBytes))
				{
					delete local [g].row;
					local [g].row = NULL;
					throw PlanError (kMergeProblem);
				}
			}
		}

        if(_tiers) _tiers->group(group,count,false,false);
		TournamentShape const shape = tournamentShape (count);
		requireCharge (shape.bytes, kMergeProblem);
		treeCharge = shape.bytes;
		try
		{
			tree.prepare (shape.slots, shape.base);
		}
		catch (...)
		{
			releaseAccounted (treeCharge);
			treeCharge = 0;
			throw;
		}
		if (tree.capacityBytes () > treeCharge)
		{
			requireCharge (tree.capacityBytes () - treeCharge, kMergeProblem);
			treeCharge = tree.capacityBytes ();
		}
		auto const play = [&] (int const left, int const right) -> int
		{
			if (left < 0)
				return right;
			if (right < 0)
				return left;
			Cursor & a = local [(size_t) left];
			Cursor & b = local [(size_t) right];
			int const cmp = compareRows (* a.row, * b.row);
			if (cmp != 0)
				return cmp < 0 ? left : right;
			if (a.order != b.order)
				return a.order < b.order ? left : right;
			return left < right ? left : right;
		};
		for (size_t g = 0;  g < count;  ++ g)
			tree.setLeaf (g, local [g].row == NULL ? -1 : (int) g);
		tree.rebuild (play);

		requireCharge (writerCost (), kMergeProblem);
		writerCharged = true;
		char path [512];
		formatRun (path, sizeof path, temps.runDirectory(reservation.tier), seq);
		bool const tsv = group [0].tsv != 0;
		writer = new RunWriter (path, tsv, group [0].fixedSize, group [0].columns);
        if(_tiers) TIER_EVENT(4,reservation.tier,seq,path,expected);
		uint64_t writtenRows = 0;
		uint64_t order = group [0].order;
		for (size_t g = 1;  g < count;  ++ g)
			if (group [g].order < order)
				order = group [g].order;

		while (tree.winner () >= 0)
		{
			size_t const best = (size_t) tree.winner ();
			writer->write (* local [best].row);
			++ writtenRows;
			Record * const old = local [best].row;
			uint64_t const oldBytes = local [best].rowBytes;
			Record * incoming = local [best].reader->next ();
			if (incoming != NULL)
			{
				uint64_t const bytes = (uint64_t) incoming->accountedBytes ();
				if ( ! charge (bytes))
				{
					delete incoming;
					throw PlanError (kMergeProblem);
				}
				local [best].row = incoming;
				local [best].rowBytes = bytes;
				tree.setLeaf (best, (int) best);
			}
			else
			{
				local [best].row = NULL;
				local [best].rowBytes = 0;
				tree.setLeaf (best, -1);
			}
			tree.replay (best, play);
			releaseAccounted (oldBytes);
			delete old;
		}

		if(_tiers) TIER_EVENT(5,reservation.tier,seq,path,expected);
        writer->finish ();
		uint64_t const serial = writer->bytesWritten ();
		uint64_t const raw = writer->fwriteBytes ();
        reservation.commit(raw);
		_bytesWritten += raw;
		_fwriteBytes += raw;
		_runDataWrite += serial;
		_intermediateOutRows += writtenRows;
		_intermediateOutBytes += serial;
		delete writer;
		writer = NULL;
		releaseAccounted (writerCost ());
		writerCharged = false;

		for (size_t g = 0;  g < local.size ();  ++ g)
		{
			if (local [g].reader != NULL)
			{
				if(_tiers) _tiers->stats[group[g].tier].readBytes=tierAdd(_tiers->stats[group[g].tier].readBytes,local[g].reader->bytesRead());
                _runDataRead += local [g].reader->bytesRead ();
				_bytesRead += local [g].reader->bytesRead ();
				delete local [g].reader;
				local [g].reader = NULL;
				releaseAccounted (readerCost ());
			}
			if (local [g].row != NULL)
			{
				releaseAccounted (local [g].rowBytes);
				delete local [g].row;
				local [g].row = NULL;
			}
		}
		tree.clear ();
		releaseAccounted (treeCharge);
		treeCharge = 0;
		{
			std::vector<Cursor> trash;
			local.swap (trash);
		}
		releaseAccounted (cursorCharge);
		cursorCharge = 0;

		produced.seq = seq;
        produced.tier=reservation.tier; produced.bytes=expected;
		produced.order = order;
		produced.rows = writtenRows;
		produced.fixedSize = group [0].fixedSize;
		produced.columns = group [0].columns;
		produced.tsv = group [0].tsv;
		for (size_t g = 0;  g < count;  ++ g)
			_intermediateInRows += group [g].rows;
		for (size_t g = 0;  g < count;  ++ g)
		{
			char oldPath [512];
			formatRun (oldPath, sizeof oldPath, temps.runDirectory(group[g].tier), group [g].seq);
			FILE * const sized = fopen (oldPath, "rb");
			if (sized != NULL)
			{
				if (fseek (sized, 0, SEEK_END) == 0)
				{
					long const bytes = ftell (sized);
					if (bytes > 0)
						_intermediateInBytes += (uint64_t) bytes;
				}
				fclose (sized);
			}
			if(_tiers) _tiers->erase(group[g]);
            else if (unlink (oldPath) != 0)
				throw PlanError ("cannot write run");
		}
	}
	catch (...)
	{
		delete writer;
		if (writerCharged)
			releaseAccounted (writerCost ());
		for (size_t g = 0;  g < local.size ();  ++ g)
		{
			if (local [g].row != NULL)
			{
				releaseAccounted (local [g].rowBytes);
				delete local [g].row;
				local [g].row = NULL;
			}
			if (local [g].reader != NULL)
			{
				if(_tiers) _tiers->stats[group[g].tier].readBytes=tierAdd(_tiers->stats[group[g].tier].readBytes,local[g].reader->bytesRead());
                _runDataRead += local [g].reader->bytesRead ();
				_bytesRead += local [g].reader->bytesRead ();
				delete local [g].reader;
				local [g].reader = NULL;
				releaseAccounted (readerCost ());
			}
		}
		if (treeCharge != 0)
		{
			tree.clear ();
			releaseAccounted (treeCharge);
		}
		if (cursorCharge != 0)
		{
			std::vector<Cursor> trash;
			local.swap (trash);
			releaseAccounted (cursorCharge);
		}
		throw;
	}
} // SortIterator::mergeGroup

int SortIterator::streamWinner () const
{ return _ovc ? _ovc->winner() : _external->tree.winner(); }
void SortIterator::syncOvcCounters (uint64_t c, uint64_t f)
{
    uint64_t d=_ovcStats.comparisons()-c;
    _comparisons+=d; _mergeComparisons+=d; _fieldComparisons+=_ovcStats.fields-f;
}

void SortIterator::armTree (uint64_t maxRecord)
{
	if (_external == NULL)
		return;
	size_t const leaves = _external->cursors.size ();
	if (_external->treeBytes != 0)
	{
		_external->tree.clear ();
		releaseAccounted (_external->treeBytes);
		_external->treeBytes = 0;
	}
	if (leaves == 0)
		return;
	TournamentShape const shape = tournamentShape (leaves);
	requireCharge (shape.bytes, kMergeProblem);
	_external->treeBytes = shape.bytes;
	try
	{
		_external->tree.prepare (shape.slots, shape.base);
	}
	catch (...)
	{
		releaseAccounted (_external->treeBytes);
		_external->treeBytes = 0;
		throw;
	}
	if (_external->tree.capacityBytes () > _external->treeBytes)
	{
		requireCharge (_external->tree.capacityBytes () - _external->treeBytes, kMergeProblem);
		_external->treeBytes = _external->tree.capacityBytes ();
	}
	for (size_t i = 0;  i < leaves;  ++ i)
		_external->tree.setLeaf (i, _external->cursors [i].row == NULL ? -1 : (int) i);
    if (_ovcRequested)
    {
        _ovcFallback = leaves<2 ? "single-source" : "budget";
        uint64_t bytes=OvcTree::bytes((size_t)shape.base);
        // Preserve all of the existing replacement/reducer reserve. The
        // old tournament remains charged too; no fan-in or spill changes.
        bool range=maxRecord<=(UINT64_MAX-64)/4;
        uint64_t reserve=range?maxRecord:UINT64_MAX;
        // Let A be charged cursor heads + resident rows + merge metadata.
        // Replacement peaks at A + old hold + replacement = A + 2*M.
        // retainHold peaks at A + output + old hold + new clone = A + 3*M.
        // They are different instants: reserve max(2*M,3*M), not their sum.
        if (range && _plan->_mode==DISTINCT) reserve=3*maxRecord;
        if (range && _plan->_mode==COUNT)
        {
            reserve=3*maxRecord+64;
            // Reuse the accepted projection bound as well: fixed input
            // becomes TSV, whose key/output may exceed the raw row size.
            bool unique=true;
            for (size_t i=0;i<_plan->_keys.size();++i)
                for (size_t j=0;j<i;++j)
                    if (_plan->_keys[i]==_plan->_keys[j]) unique=false;
            if (!unique) _ovcFallback="projection-reserve";
            int kind=-1;
            for (size_t i=0;i<leaves;++i)
                if (_external->cursors[i].row) {kind=_external->cursors[i].row->isTsv()?1:0;break;}
            uint64_t keyBytes=0,outputBytes=0;
            upperCountSizes(_plan->_input->columnCount(),_plan->_keys.size(),maxRecord,kind,keyBytes,outputBytes);
            if (keyBytes>UINT64_MAX-maxRecord || outputBytes>UINT64_MAX-maxRecord-keyBytes) range=false;
            else if (maxRecord+keyBytes+outputBytes>reserve) reserve=maxRecord+keyBytes+outputBytes;
            // Repeated projections can duplicate a heap string. Without a
            // bound for that multiplicity, retain the original sorter.
            if (!unique) range=false;
        }
        // First heads may contain NULLs/small fields. Every disk head can
        // later grow to M independently; resident rows are already charged
        // in full and must not be charged a second time here.
        uint64_t growth=0;
        for (size_t i=0;i<leaves;++i)
        {
            Cursor const & c=_external->cursors[i];
            if (!c.resident && c.row && c.rowBytes<maxRecord)
            {
                uint64_t delta=maxRecord-c.rowBytes;
                if (growth>UINT64_MAX-delta) range=false;
                else growth+=delta;
            }
        }
        if (growth>UINT64_MAX-reserve) range=false;
        else reserve+=growth;
        if (!range && strcmp(_ovcFallback,"projection-reserve")!=0) _ovcFallback="representation";
        if (range && leaves>=2 && bytes <= UINT64_MAX-reserve && fitsAt(_accounted,bytes+reserve))
        {
            requireCharge(bytes,kMergeProblem);
            try
            {
#ifdef CS764_OVC_TEST
                if (cs764_ovc_test_hook) cs764_ovc_test_hook(1);
#endif
                _ovc=new OvcTree((size_t)shape.base,_plan->_legacy?NULL:&_plan->_keys,_ovcControl,_ovcStats);
                _ovcBytes=bytes;
                uint64_t c=_ovcStats.comparisons(), f=_ovcStats.fields;
                try {
                _ovc->build(leaves,
                    [&](int i) { return _external->cursors[(size_t)i].row; },
                    [&](int a,int b) {
                        uint64_t x=_external->cursors[(size_t)a].order, y=_external->cursors[(size_t)b].order;
                        return x!=y?x<y:a<b;
                    });
                } catch (...) { syncOvcCounters(c,f); throw; }
                syncOvcCounters(c,f);
                _ovcFallback="none";
                return;
            }
            catch (...) { if (!_ovc) releaseAccounted(bytes); throw; }
        }
    }
	_external->tree.rebuild ([&] (int const left, int const right) -> int
	{
		if (left < 0)
			return right;
		if (right < 0)
			return left;
		Cursor & a = _external->cursors [(size_t) left];
		Cursor & b = _external->cursors [(size_t) right];
		int const cmp = compareRows (* a.row, * b.row);
		if (cmp != 0)
			return cmp < 0 ? left : right;
		if (a.order != b.order)
			return a.order < b.order ? left : right;
		return left < right ? left : right;
	});
} // SortIterator::armTree

// Disk runs the final stream can open. The resident leaf is already in
// `accounted` and does not take a reader or a page. The final stream does
// not reserve a writer. `giveBack` is resident bytes that a spill would free.
static uint64_t diskFanIn (uint64_t const accounted, uint64_t const giveBack,
		bool const residentLeaf, uint64_t const maxRecord, SortMode const mode, bool tiered)
{
	if (accounted > (uint64_t) MEMORY_SIZE)
		return 0;
	uint64_t room = (uint64_t) MEMORY_SIZE - accounted;
	if (giveBack > (uint64_t) MEMORY_SIZE - room)
		room = (uint64_t) MEMORY_SIZE;
	else
		room += giveBack;
	uint64_t const distinctHold = (mode == DISTINCT) ? maxRecord : 0;
	uint64_t const countHold = (mode == COUNT) ? maxRecord + maxRecord + 64 : 0;
	// The loaded disk row, and the next one charged before it is released.
	uint64_t fixed = maxRecord + maxRecord + distinctHold + countHold;
    // Tier mode retains its bounded manifest window through consumption.
    // The off path frees that window after arming; reserve the replacement
    // handoff at the now-retained-window peak, rather than spending its bytes.
    if(tiered) { if(maxRecord>UINT64_MAX-fixed) return 0; fixed+=maxRecord; }
	if (residentLeaf)
	{
		uint64_t const leaf = (uint64_t) sizeof (Cursor) + 4u * (uint64_t) sizeof (int);
		if (fixed > ~(uint64_t) 0 - leaf)
			return 0;
		fixed += leaf;
	}
	uint64_t const per = (uint64_t) sizeof (Cursor) + 4u * (uint64_t) sizeof (int)
			+ readerCost () + maxRecord + (uint64_t) sizeof (DiskRun);
	if (per == 0  ||  room < fixed  ||  (room - fixed) < per)
		return 0;
	return (room - fixed) / per;
} // diskFanIn

// One pass. The window is bounded by the intermediate fan-in, not by the
// number of runs. The result is a lower bound on rows rewritten to reduce
// the run count by `excess`.
uint64_t SortIterator::cheapestReduceRows (TempSpace const & temps, uint64_t const excess,
		uint64_t const groupCap, uint64_t & readBytes)
{
	if (excess == 0  ||  groupCap < 2)
		return 0;
	uint64_t window = excess + 1;
	if (window > groupCap)
		window = groupCap;
	if (window < 2)
		window = 2;
	uint64_t ringCharge = window * (uint64_t) sizeof (uint64_t);
	requireCharge (ringCharge, kMergeProblem);
	char path [512];
	formatLeaf (path, sizeof path, temps.directory (), "manifest.bin");
	ManifestFile in (path, false, temps.tiered());
	std::vector<uint64_t> ring;
	ring.reserve ((size_t) window);
	if (ring.capacity () > (size_t) window)
	{
		uint64_t const extra = (uint64_t) (ring.capacity () - (size_t) window)
				* (uint64_t) sizeof (uint64_t);
		requireCharge (extra, kMergeProblem);
		ringCharge += extra;
	}
	ring.resize ((size_t) window, 0);
	uint64_t best = ~(uint64_t) 0;
	try
	{
	size_t at = 0;
	size_t filled = 0;
	uint64_t sum = 0;
	DiskRun entry;
	while (in.read (entry))
	{
		if (filled == (size_t) window)
			sum -= ring [at];
		else
			++ filled;
		ring [at] = entry.rows;
		sum += entry.rows;
		at = (at + 1) % (size_t) window;
		if (filled == (size_t) window  &&  sum < best)
			best = sum;
	}
	if (filled >= 2  &&  filled < (size_t) window  &&  sum < best)
		best = sum;
	readBytes += in.bytes ();
	in.closeOk ();
	}
	catch (...)
	{
		releaseAccounted (ringCharge);
		throw;
	}
	releaseAccounted (ringCharge);
	ringCharge = 0;
	if (best == ~(uint64_t) 0)
		return 0;
	uint64_t const step = window - 1;
	uint64_t const groups = (excess + step - 1) / step;
	if (groups != 0  &&  best > ~(uint64_t) 0 / groups)
		return ~(uint64_t) 0;
	return best * groups;
} // cheapestReduceRows

void SortIterator::mergeUntil (TempSpace & temps, uint64_t const maxRecord)
{
	uint64_t const limit = fanInFor (maxRecord);
	bool const residentLeaf = ! _residentHold.empty ();
	uint64_t const finalDisk = diskFanIn (_accounted, 0, residentLeaf, maxRecord,
			_plan->_mode, _tiers!=NULL);
	_fanInLimit = finalDisk;
	if (limit > _intermediateFanIn)
		_intermediateFanIn = limit;
	uint64_t const manifestBefore = _bytesRead;
	uint64_t live = countManifest (temps, _bytesRead);
	_manifestRead += _bytesRead - manifestBefore;
	if (live >= 2  &&  live > finalDisk  &&  limit < 2)
		throw PlanError (kMergeProblem);
	if (live == 1  &&  finalDisk < 1)
		throw PlanError (kMergeProblem);

	while (limit >= 2  &&  live >= 2  &&  live > finalDisk)
	{
		uint64_t const before = live;
		char manifest [512];
		char tmp [512];
		formatLeaf (manifest, sizeof manifest, temps.directory (), "manifest.bin");
		formatLeaf (tmp, sizeof tmp, temps.directory (), "manifest.tmp");
		uint64_t const excess = live - finalDisk;
		// Intermediate fan-in includes a writer. Final fan-in does not.
		// Touch only enough adjacent runs to remove the excess. One group
		// merges the cheapest window. Several groups share one pass and are
		// not a full-size tile that rewrites runs the excess does not need.
		// The search ring is at most two fan-ins. A longer span stays on the
		// tail so a large prefix is not rewritten every round.
		uint64_t groups = (excess + limit - 2) / (limit - 1);
		uint64_t maxGroups = live / 2;
		if (maxGroups == 0)
			maxGroups = 1;
		if (groups > maxGroups)
			groups = maxGroups;
		if (groups == 0)
			groups = 1;
		uint64_t want = excess;
		uint64_t reduceRoom = groups * (limit - 1);
		if (want > reduceRoom)
			want = reduceRoom;
		uint64_t touched = want + groups;
		if (touched > live)
			touched = live;
		while (groups > 1  &&  touched < (groups - 1) * limit + 2)
		{
			-- groups;
			want = excess;
			reduceRoom = groups * (limit - 1);
			if (want > reduceRoom)
				want = reduceRoom;
			touched = want + groups;
			if (touched > live)
				touched = live;
		}
		uint64_t chunk = limit;
		if (groups == 1  ||  chunk > touched)
			chunk = touched;
		if (chunk < 2)
			chunk = 2;
		bool const seek = touched <= limit * 2;
		uint64_t start = live - touched;
		if (seek)
		{
			uint64_t ringCharge = touched * (uint64_t) sizeof (uint64_t);
			requireCharge (ringCharge, kMergeProblem);
			try
			{
				std::vector<uint64_t> ring;
				ring.reserve ((size_t) touched);
				if (ring.capacity () > (size_t) touched)
				{
					uint64_t const extra = (uint64_t)
							(ring.capacity () - (size_t) touched)
							* (uint64_t) sizeof (uint64_t);
					requireCharge (extra, kMergeProblem);
					ringCharge += extra;
				}
				ring.resize ((size_t) touched);
				uint64_t const scanBefore = _bytesRead;
				ManifestFile scan (manifest, false, temps.tiered());
				DiskRun looked;
				uint64_t sum = 0;
				uint64_t index = 0;
				uint64_t bestSum = ~(uint64_t) 0;
				while (scan.read (looked))
				{
					if (index >= touched)
						sum -= ring [(size_t) (index % touched)];
					ring [(size_t) (index % touched)] = looked.rows;
					sum += looked.rows;
					if (index + 1 >= touched  &&  sum < bestSum)
					{
						bestSum = sum;
						start = index + 1 - touched;
					}
					++ index;
				}
				_bytesRead += scan.bytes ();
				_manifestRead += _bytesRead - scanBefore;
				scan.closeOk ();
			}
			catch (...)
			{
				releaseAccounted (ringCharge);
				throw;
			}
			releaseAccounted (ringCharge);
		}
		bool merged = false;
		uint64_t groupCharge = chunk * (uint64_t) sizeof (DiskRun);
		requireCharge (groupCharge, kMergeProblem);
		try
		{
			std::vector<DiskRun> window;
			window.reserve ((size_t) chunk);
			if (window.capacity () > (size_t) chunk)
			{
				uint64_t const extra = (uint64_t)
						(window.capacity () - (size_t) chunk)
						* (uint64_t) sizeof (DiskRun);
				requireCharge (extra, kMergeProblem);
				groupCharge += extra;
			}
			ManifestFile in (manifest, false, temps.tiered());
			ManifestFile out (tmp, true, temps.tiered());
			uint64_t index = 0;
			uint64_t const span = touched;
			uint64_t target = chunk;
			if (target > span)
				target = span;
			DiskRun entry;
			while (in.read (entry))
			{
				bool const selected = index >= start  &&  index < start + span;
				if (selected)
				{
					window.push_back (entry);
					bool const atEnd = index + 1 == start + span;
					if (window.size () == (size_t) target  ||  atEnd)
					{
						if (window.size () >= 2)
						{
							DiskRun produced;
							mergeGroup (& window [0], window.size (), temps,
									produced);
							out.write (produced);
							merged = true;
						}
						else
							out.write (window [0]);
						window.clear ();
						uint64_t const consumed = index + 1 - start;
						uint64_t const left = span - consumed;
						target = chunk < left ? chunk : left;
					}
				}
				else
					out.write (entry);
				++ index;
			}
			for (size_t i = 0;  i < window.size ();  ++ i)
				out.write (window [i]);
			_manifestRead += in.bytes ();
			_bytesRead += in.bytes ();
			_manifestWrite += out.bytes ();
			_bytesWritten += out.bytes ();
			out.closeOk ();
			in.closeOk ();
			{
				std::vector<DiskRun> trash;
				window.swap (trash);
			}
			releaseAccounted (groupCharge);
			groupCharge = 0;
			if ( ! merged)
				throw PlanError ("cannot write run");
		}
		catch (...)
		{
			if (groupCharge != 0)
				releaseAccounted (groupCharge);
			throw;
		}
		if (rename (tmp, manifest) != 0)
			throw PlanError ("cannot write run");
		if (merged)
			++ _mergeRounds;
		uint64_t const recountBefore = _bytesRead;
		live = countManifest (temps, _bytesRead);
		_manifestRead += _bytesRead - recountBefore;
		if (live >= before)
			throw PlanError ("cannot write run");
	}
	streamRuns (temps, maxRecord);
} // SortIterator::mergeUntil


void SortIterator::streamRuns (TempSpace & temps, uint64_t const maxRecord)
{
	uint64_t const streamBefore = _bytesRead;
	uint64_t const n = countManifest (temps, _bytesRead);
	_manifestRead += _bytesRead - streamBefore;
	uint64_t runCharge = (uint64_t) n * (uint64_t) sizeof (DiskRun);
	if (n > 0)
		requireCharge (runCharge, kMergeProblem);
	std::vector<DiskRun> runs;
	try
	{
		if (n > 0)
		{
			runs.reserve ((size_t) n);
			if (runs.capacity () > (size_t) n)
			{
				uint64_t const extra = (uint64_t) (runs.capacity () - (size_t) n)
						* (uint64_t) sizeof (DiskRun);
				requireCharge (extra, kMergeProblem);
				runCharge += extra;
			}
			char manifest [512];
			formatLeaf (manifest, sizeof manifest, temps.directory (), "manifest.bin");
			ManifestFile in (manifest, false, temps.tiered());
			DiskRun entry;
			while (in.read (entry))
				runs.push_back (entry);
			_bytesRead += in.bytes ();
			in.closeOk ();
			if (runs.size () != (size_t) n)
				throw PlanError ("truncated run");
		}
	}
	catch (...)
	{
		if (runCharge != 0)
			releaseAccounted (runCharge);
		throw;
	}

	requireCharge ((uint64_t) sizeof (SortExternal), kMergeProblem);
	try
	{
		_external = new SortExternal ();
	}
	catch (...)
	{
		releaseAccounted ((uint64_t) sizeof (SortExternal));
		throw;
	}
	_external->temps.steal (temps);

	try
	{
		size_t const leaves = runs.size ()
				+ (_residentHold.empty () ? 0u : 1u);
		if (leaves > 0)
		{
			// One buffer for the disk cursors and the resident leaf.
			// Growing a second time would hold both buffers at once.
			uint64_t cursorCharge = (uint64_t) leaves * (uint64_t) sizeof (Cursor);
			requireCharge (cursorCharge, kMergeProblem);
			_external->cursors.reserve (leaves);
			if (_external->cursors.capacity () > leaves)
			{
				uint64_t const extra = (uint64_t)
						(_external->cursors.capacity () - leaves)
						* (uint64_t) sizeof (Cursor);
				requireCharge (extra, kMergeProblem);
				cursorCharge += extra;
			}
			_external->cursors.resize (runs.size ());
			(void) cursorCharge;

            size_t readAheadCandidate = 0;
            for (size_t i = 1; i < runs.size (); ++i)
                if (runs[i].rows > runs[readAheadCandidate].rows) readAheadCandidate = i;
			for (size_t i = 0;  i < runs.size ();  ++ i)
			{
				requireCharge (readerCost (), kMergeProblem);
				char path [512];
				formatRun (path, sizeof path, _external->temps.runDirectory(runs[i].tier), runs [i].seq);
				try
				{
					if(_tiers) TIER_EVENT(7,runs[i].tier,runs[i].seq,path,runs[i].bytes);
                    _external->cursors [i].reader = new RunReader (path);
				}
				catch (...)
				{
					releaseAccounted (readerCost ());
					throw;
				}
                if(_tiers) validateTierRun(path,runs[i],*_external->cursors[i].reader);
                if (_readAheadEnabled && i == readAheadCandidate)
                {
                    _readAheadFallback = _external->cursors [i].reader->enableReadAhead ();
#ifdef CS764_READ_AHEAD_TEST
                    if (cs764_read_ahead_test_hooks && cs764_read_ahead_test_hooks->failAfterStart)
                        throw PlanError ("read-ahead test init failure");
#endif
                }
				_external->cursors [i].order = runs [i].order;
				_external->cursors [i].row = _external->cursors [i].reader->next ();
				if (_external->cursors [i].row != NULL)
				{
					_external->cursors [i].rowBytes =
							(uint64_t) _external->cursors [i].row->accountedBytes ();
					if ( ! charge (_external->cursors [i].rowBytes))
					{
						delete _external->cursors [i].row;
						_external->cursors [i].row = NULL;
						throw PlanError (kMergeProblem);
					}
				}
			}
		}
		if(_tiers) _tiers->group(runs.empty()?NULL:&runs[0],runs.size(),true,!_residentHold.empty());
        if ( ! _residentHold.empty ())
		{
			size_t const at = _external->cursors.size ();
			_external->cursors.resize (at + 1);
			_external->resident.swap (_residentHold);
			_external->residentPos = 0;
			Cursor & resident = _external->cursors [at];
			resident.resident = true;
			resident.order = _residentOrder;
			resident.row = _external->resident [0];
			_external->resident [0] = NULL;
			_external->residentPos = 1;
			resident.rowBytes = resident.row->accountedBytes ();
		}
		if ((uint64_t) _external->cursors.size () > _fanIn)
			_fanIn = (uint64_t) _external->cursors.size ();
		if (_external->cursors.size () >= 2)
		{
			_countingMerge = true;
			++ _mergeRounds;
		}
        // Preserve the accepted off-path allocation overlap exactly. OVC
        // attempts may release the no-longer-needed manifest window first.
        if (!_ovcRequested && !_external->cursors.empty()) armTree(maxRecord);
        if(_tiers) _tiers->finalRuns.swap(runs);
        else {
            std::vector<DiskRun> trash; runs.swap(trash);
            if(runCharge) releaseAccounted(runCharge);
        }
        runCharge=0;
        if (_ovcRequested && !_external->cursors.empty()) armTree(maxRecord);
	}
	catch (...)
	{
		if (runCharge != 0)
			releaseAccounted (runCharge);
		throw;
	}
} // SortIterator::streamRuns

void SortIterator::build ()
{
	Record::resetAccountedCalls ();
    // Tier mode retains the immutable child summary through verification.
    if(_tiers && dynamic_cast<WitnessPlan const *>(_plan->_input))
        requireCharge(sizeof(WitnessRun),"storage tier summary does not fit in MEMORY_SIZE");
    IteratorOwner input (_plan->_input->init ());
	Batch batch;
	TempSpace temps;
    temps.configure(_tiers);
	uint64_t maxRecord = 0;
	uint64_t seen = 0;
	uint64_t manifestRuns = 0;
	bool spillable = true;
	Record * pending = NULL;
	bool pendingCharged = false;

	struct SummaryHold
	{
		WitnessRun * run;
		SummaryHold () : run (NULL) {}
		~SummaryHold () { delete run; }
		WitnessRun * release ()
		{
			WitnessRun * const held = run;
			run = NULL;
			return held;
		}
	} summary;

	try
	{
		for (;;)
		{
			if (pending == NULL)
			{
				// Decide from the next row's own size. The largest row seen
				// so far is not a bound. Eof leaves the resident batch in
				// memory. Unknown is only for a source that cannot say, and
				// that path still spills a non-empty batch before reading.
				bool const withWriter = spillable;
				uint64_t const room = maxIncoming (batch, withWriter);
				InputPeek peek;
				{
					ChildPhase const peekPhase (0);
					peek = input.get ()->peekNext (room);
					(void) peekPhase;
				}
				// Eof still has to be read. A witness marks its run complete only
				// from next() returning NULL, and the sort keeps that summary.
				bool const known = peek.kind == InputPeekKnown;
				bool peekProjected = false;
				uint64_t peekKey = 0;
				uint64_t peekOutput = 0;
				if (known)
					peekProjected = exactFromPeek (_plan->_keys, peek, peekKey, peekOutput);
				// Column heaps may be absent. Build the row inside the source,
				// which still owns it, and read the real key before this sort
				// charges the record or reserves a writer beside it.
				if (known  &&  ! peekProjected  &&  _plan->_mode == COUNT
						&&  peek.bytes <= (uint64_t) MEMORY_SIZE
						&&  ! _plan->_keys.empty ())
				{
					ChildPhase const refinePhase (0);
					uint64_t refinedKey = 0;
					uint64_t refinedOutput = 0;
					bool const refined = input.get ()->measureCountProjection (
							& _plan->_keys [0], (int) _plan->_keys.size (),
							refinedKey, refinedOutput);
					(void) refinePhase;
					if (refined)
					{
						peekProjected = true;
						peekKey = refinedKey;
						peekOutput = refinedOutput;
					}
				}
				if (peek.kind == InputPeekUnknown)
				{
					if ( ! batch.rows.empty ()  &&  spillable)
					{
						if (spillFits (batch))
						{
							spillBatch (batch, temps);
							++ manifestRuns;
							continue;
						}
						if (manifestRuns == 0)
						{
							spillable = false;
							continue;
						}
						throw PlanError (kSpillProblem);
					}
				}
				else if (peek.kind != InputPeekEof
						&&  ( ! known  ||  ! incomingFits (batch, peek.bytes, withWriter,
								peekProjected, peekKey, peekOutput)))
				{
					bool const noRuns = manifestRuns == 0;
					uint64_t const memRoom = maxIncoming (batch, false);
					bool const memFits = known
							&&  incomingFits (batch, peek.bytes, false,
									peekProjected, peekKey, peekOutput);
					bool const retryWider = peek.kind == InputPeekNeedRoom
							&&  memRoom > room;
					if (batch.rows.empty ())
					{
						// An empty batch cannot be spilled. Drop the writer
						// only when the whole unread input fits without it.
						if (spillable  &&  noRuns  &&  memFits
								&&  unreadFits (batch, input.get ()))
						{
							spillable = false;
							continue;
						}
						if (spillable  &&  noRuns  &&  retryWider)
						{
							spillable = false;
							continue;
						}
						if (known)
						{
							uint64_t const alone = peek.bytes
									+ (uint64_t) sizeof (Record *);
							if (peek.bytes > (uint64_t) MEMORY_SIZE
									||  alone > (uint64_t) MEMORY_SIZE)
								throw PlanError (kRecordProblem);
							throw PlanError (kSpillProblem);
						}
						throw PlanError (kRecordProblem);
					}
					// NeedRoom only means the size was not learned yet.
					// Ask again with the in-memory room before writing a run.
					if (spillable  &&  noRuns  &&  retryWider  &&  batch.rows.empty ())
					{
						spillable = false;
						continue;
					}
					// The next row does not fit with the current reservation.
					// That is the writer, or a COUNT batch the sort can hold
					// but cannot aggregate. Keep the batch in memory when
					// nothing has been spilled and every unread row still
					// fits without the writer, including that aggregation.
					// Crossing that line is otherwise too late: once the
					// batch itself cannot be written, a later row that does
					// not fit has nowhere to go. Spill first while the writer
					// still fits, including the directory path on the first
					// spill.
					if (spillable  &&  noRuns  &&  memFits
							&&  unreadFits (batch, input.get ()))
					{
						spillable = false;
						continue;
					}
					{
						size_t chunk = spillChunk (batch, peek.bytes, manifestRuns);
						size_t const fit = spillablePrefix (batch);
						if (fit == 0)
						{
							if (noRuns  &&  memFits)
							{
								spillable = false;
								continue;
							}
							throw PlanError (kSpillProblem);
						}
						if (chunk > fit)
							chunk = fit;
						spillPrefix (batch, temps, chunk);
						++ manifestRuns;
						spillable = true;
						continue;
					}
					// spillable == false is not a failure by itself. The row
					// may still fit, or the batch may still be writable.
					if (noRuns  &&  memFits)
					{
						spillable = false;
						continue;
					}
					throw PlanError (kSpillProblem);
				}

				{
					ChildPhase const nextPhase (2);
					pending = input.get ()->next ();
					if (pending != NULL  &&  cs764_adopt_record != NULL)
						cs764_adopt_record (pending);
					(void) nextPhase;
				}
				if (pending == NULL)
					break;
				uint64_t const rec = (uint64_t) pending->accountedBytes ();
				bool recordProjected = false;
				uint64_t recordKey = 0;
				uint64_t recordOutput = 0;
				if (_plan->_mode == COUNT)
				{
					pending->countProjection (_plan->_keys, recordKey, recordOutput);
					recordProjected = true;
				}
				if (known  &&  rec > peek.bytes
						&&  ! incomingFits (batch, rec, spillable,
								recordProjected, recordKey, recordOutput))
				{
					delete pending;
					pending = NULL;
					uint64_t const alone = rec + (uint64_t) sizeof (Record *);
					if (alone > (uint64_t) MEMORY_SIZE)
						throw PlanError (kRecordProblem);
					throw PlanError (kSpillProblem);
				}
				if ( ! charge (rec))
				{
					delete pending;
					pending = NULL;
					// The row is already allocated. It does not fit on top of
					// what this sort is holding. That is the single-record
					// error only when the row would not fit by itself.
					uint64_t const alone = rec + (uint64_t) sizeof (Record *);
					if (alone > (uint64_t) MEMORY_SIZE)
						throw PlanError (kRecordProblem);
					throw PlanError (kSpillProblem);
				}
				pendingCharged = true;
				if (rec > maxRecord)
					maxRecord = rec;
			}

			if (batch.rows.empty ())
			{
				uint64_t const pendingBytes = (uint64_t) pending->accountedBytes ();
				bool recordProjected = false;
				uint64_t recordKey = 0;
				uint64_t recordOutput = 0;
				if (_plan->_mode == COUNT)
				{
					pending->countProjection (_plan->_keys, recordKey, recordOutput);
					recordProjected = true;
				}
				if (canAdd (batch, _accounted, true, pendingBytes,
						recordProjected, recordKey, recordOutput))
				{
					commitRow (batch, pending, seen);
					pending = NULL;
					pendingCharged = false;
					spillable = true;
					continue;
				}
				if (manifestRuns == 0  &&  canAdd (batch, _accounted, false, pendingBytes,
						recordProjected, recordKey, recordOutput))
				{
					commitRow (batch, pending, seen);
					pending = NULL;
					pendingCharged = false;
					spillable = false;
					continue;
				}
				uint64_t const alone = (uint64_t) pending->accountedBytes ()
						+ (uint64_t) sizeof (Record *);
				releaseAccounted ((uint64_t) pending->accountedBytes ());
				delete pending;
				pending = NULL;
				pendingCharged = false;
				if (alone > (uint64_t) MEMORY_SIZE)
					throw PlanError (kRecordProblem);
				throw PlanError (kSpillProblem);
			}

			uint64_t const pendingBytes = (uint64_t) pending->accountedBytes ();
			bool recordProjected = false;
			uint64_t recordKey = 0;
			uint64_t recordOutput = 0;
			if (_plan->_mode == COUNT)
			{
				pending->countProjection (_plan->_keys, recordKey, recordOutput);
				recordProjected = true;
			}
			// Once a run exists, leave room for the next disk row to be
			// charged before the current one is released.
			bool const handoffRoom = manifestRuns == 0
					||  fitsAt (_accounted, pendingBytes + pendingBytes);
			if (spillable  &&  handoffRoom
					&&  canAdd (batch, _accounted, true, pendingBytes,
					recordProjected, recordKey, recordOutput))
			{
				commitRow (batch, pending, seen);
				pending = NULL;
				pendingCharged = false;
				continue;
			}
			if (spillable)
			{
				size_t chunk = spillChunk (batch, pendingBytes, manifestRuns);
				size_t const fit = spillablePrefix (batch);
				if (fit > 0)
				{
					if (chunk > fit)
						chunk = fit;
					spillPrefix (batch, temps, chunk);
					++ manifestRuns;
					continue;
				}
			}
			if ( ! spillable  &&  canAdd (batch, _accounted, false, pendingBytes,
					recordProjected, recordKey, recordOutput))
			{
				commitRow (batch, pending, seen);
				pending = NULL;
				pendingCharged = false;
				continue;
			}
			// This row is still owned and charged. A writer has to fit beside
			// it. Dropping the charge while the record is alive hides the
			// bytes from the ledger.
			if ( ! batch.rows.empty ()  &&  spillFits (batch))
			{
				spillBatch (batch, temps);
				++ manifestRuns;
				spillable = true;
				continue;
			}
			releaseAccounted ((uint64_t) pending->accountedBytes ());
			delete pending;
			pending = NULL;
			pendingCharged = false;
			throw PlanError (kSpillProblem);
		}
	}
	catch (...)
	{
		if (pendingCharged  &&  pending != NULL)
			releaseAccounted ((uint64_t) pending->accountedBytes ());
		delete pending;
		pending = NULL;
		if (_dirAccounted != 0)
			releaseAccounted (_dirAccounted);
		_dirAccounted = 0;
		throw;
	}

	WitnessIterator * const witness =
			dynamic_cast <WitnessIterator *> (input.get ());
	if (witness != NULL)
		summary.run = witness->releaseRun ();
	Iterator * const child = input.get ();
	input.release ();
	delete child;

	if (manifestRuns == 0  &&  _plan->_mode == COUNT  &&  ! batch.rows.empty ())
	{
		// The load loop refuses a row that would make this aggregation
		// impossible. This is the same test for a batch that is already
		// resident at end of input: spill it if it cannot be finished,
		// instead of sorting it and failing inside the reducer.
		if ( ! countFinishFits (_accounted, batch.minRow, batch.maxKey,
				batch.maxOutput))
		{
			if ( ! spillFits (batch))
				throw PlanError (kSpillProblem);
			spillBatch (batch, temps);
			++ manifestRuns;
		}
	}

	if (manifestRuns == 0)
	{
		if (batch.rows.size () >= 2)
			sortRows (batch.rows);
		_rows.swap (batch.rows);
		batch.pointerBytes = 0;
		batch.recordBytes = 0;
		_residentRows = (uint64_t) _rows.size ();
		_residentBytes = 0;
		for (size_t i = 0;  i < _rows.size ();  ++ i)
			_residentBytes += (uint64_t) _rows [i]->accountedBytes ();
		_consumed = (RowCount) _rows.size ();
		if (_plan->_mode != DISTINCT  &&  _plan->_mode != COUNT)
			_output = _consumed;
		applyDefect ();
		_inputSummary = summary.release ();
		traceprintf ("in-memory sort consumed %lu rows; peak accounted %lu of %lu\n",
				(unsigned long) _consumed,
				(unsigned long) _peakAccounted,
				(unsigned long) MEMORY_SIZE);
		_loadAccountedCalls = Record::accountedCallCount ();
		return;
	}

	if ( ! batch.rows.empty ())
		adoptResident (batch);
	releasePointerBuffer (batch);
	if ( ! _residentHold.empty ()  &&  manifestRuns > 0)
	{
		// Largest tail that still lets the final stream open every run.
		// Spilling the prefix adds one run, so the fan-in has to cover it.
		// The tail may be empty when that is cheaper than another merge.
		size_t best = _residentHold.size () + 1;
		for (size_t keep = _residentHold.size ();  ;  -- keep)
		{
			uint64_t freed = 0;
			for (size_t i = 0;  i < _residentHold.size () - keep;  ++ i)
				freed += (uint64_t) _residentHold [i]->accountedBytes ();
			if (freed > _accounted)
				break;
			uint64_t const runsAfter = manifestRuns
					+ (keep < _residentHold.size () ? 1u : 0u);
			uint64_t const fan = diskFanIn (_accounted - freed, 0, keep > 0,
					maxRecord, _plan->_mode, _tiers!=NULL);
			if (fan >= runsAfter)
			{
				best = keep;
				break;
			}
			if (keep == 0)
				break;
		}
		// No tail can open every run in one pass. Spill the resident so the
		// intermediate merge has room for a writer and two readers.
		if (best > _residentHold.size ())
			best = 0;
		if (best < _residentHold.size ())
		{
			size_t const spill = _residentHold.size () - best;
			uint64_t const inter = fanInFor (maxRecord);
			uint64_t keepRewrite = 0;
			if (inter >= 2  &&  manifestRuns >= 2)
			{
				uint64_t const scanBefore = _bytesRead;
				keepRewrite = cheapestReduceRows (temps,
						manifestRuns > 1 ? manifestRuns - 1 : 1, inter, _bytesRead);
				_manifestRead += _bytesRead - scanBefore;
			}
			_choiceKeepRows = keepRewrite;
			_choiceSpillRows = (uint64_t) spill;
			spillResidentPrefix (temps, spill);
			++ manifestRuns;
		}
	}
	mergeUntil (temps, maxRecord);
	_consumed = (RowCount) seen;
	if (_plan->_mode != DISTINCT  &&  _plan->_mode != COUNT)
		_output = _consumed;
	_inputSummary = summary.release ();
	if (_plan->_defect != SortOk  &&  _external != NULL
			&&  _plan->_mode == PLAIN)
		materializeDefect ();
	traceprintf ("external sort runs=%lu rounds=%lu fan_in=%lu peak=%lu budget=%lu\n",
			(unsigned long) _initialRuns,
			(unsigned long) _mergeRounds,
			(unsigned long) _fanIn,
			(unsigned long) _peakAccounted,
			(unsigned long) MEMORY_SIZE);
	_loadAccountedCalls = Record::accountedCallCount ();
	(void) manifestRuns;
} // SortIterator::build
