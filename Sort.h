#pragma once

#include <vector>

#include "Aggregate.h"
#include "RunStore.h"
#include "Ovc.h"
#include "PlanTypes.h"
#include "Witness.h"

class TierStorage;
class Batch;
class TempSpace;
struct DiskRun;

enum SortDefect
{
	SortOk,
	SortDisorder,
	SortDropLast,
	SortMutateNonKey,
	// Applied while emitting, after the pre-dedup summaries are updated.
	SortDistinctOmit,
	SortDistinctRepeat,
	SortDistinctMutate,
	SortDistinctDisorder,
	// Classification only. The expected unique summary does not read this.
	SortDistinctFirstColumn
};

class SortPlan : public Plan, public WitnessedOperator
{
	friend class SortIterator;
public:
	SortPlan (Plan * const input);  // phase 1: the whole fixed-length record
	SortPlan (Plan * const input, std::vector<int> const & keys,
			SortMode mode = PLAIN, int counted = ALL_ROWS);
	~SortPlan ();
	Iterator * init () const;
	int columnCount () const;
	PlanRecordKind recordKind () const { return _mode == COUNT ? PlanRecordsTsv : _input->recordKind (); }
	// Comparisons of the iterator this plan finished most recently.
	// Witness checks are not included. A second init replaces this number
	// only when that iterator is destroyed.
	uint64_t finishedComparisonCount () const { return _finishedComparisons; }

	// Test hook. Official plans leave this at SortOk. It changes the rows
	// after the real sort, so a witness can be shown a broken result.
	void setDefect (SortDefect const defect) { _defect = defect; }

	// Per plan. Default on. Not a process-wide switch: each plan keeps its
	// own flag, and each iterator keeps its own counters.
	void setAdaptiveEnabled (bool const enabled) { _adaptive = enabled; }
	bool adaptiveEnabled () const { return _adaptive; }
	// Cache-sized in-memory subruns. Default on. Same merge tree as the
	// original bottom-up sort; only the order of independent merges changes.
	void setCacheRunsEnabled (bool const enabled) { _cacheRuns = enabled; }
	bool cacheRunsEnabled () const { return _cacheRuns; }
    void setReadAheadEnabled (bool enabled) { _readAhead = enabled; }
    bool readAheadEnabled () const { return _readAhead; }
    void setOffsetValueCodingEnabled (bool v) { _ovcEnabled=v; }
    bool offsetValueCodingEnabled () const { return _ovcEnabled; }
    void setOffsetValueCodingFullScanControl (bool v) { _ovcControl=v; }
    void setStorageTiersEnabled(bool v) { _storageTiers=v; }
    void setStorageTierDirectories(char const *ssdRoot,char const *hddRoot);
    void setStorageTierDirectories(std::string const &ssdRoot,std::string const &hddRoot) { setStorageTierDirectories(ssdRoot.c_str(),hddRoot.c_str()); }
    void setStorageTierLimits(uint64_t ssdBytes,uint64_t hddBytes);

	bool checksSortedOutput () const { return true; }
	// COUNT reports positions in the aggregate row, not the input columns.
	std::vector<int> const & sortedKeys () const
	{
		return _mode == COUNT ? _outputKeys : _keys;
	}
	bool sortsWholeRecord () const { return _legacy; }
	Plan * sortedInput () const { return _input; }
	bool removesDuplicates () const { return _mode == DISTINCT; }
	bool aggregates () const { return _mode == COUNT; }
	void setCountFault (CountFault const fault) { _countFault = fault; }
private:
	Plan * const _input;
	std::vector<int> const _keys;
	std::vector<int> _outputKeys;
	SortMode const _mode;
	int const _counted;
	CountFault _countFault;
	bool const _legacy;
	SortDefect _defect;
	bool _adaptive;
	bool _cacheRuns;
    bool _readAhead;
    bool _ovcEnabled, _ovcControl;
    bool _storageTiers;
    std::string _ssdRoot,_hddRoot;
    uint64_t _ssdLimit,_hddLimit;
	mutable uint64_t _finishedComparisons;
	mutable uint64_t _finishedFieldComparisons;
}; // class SortPlan

class SortIterator : public Iterator, public DistinctCheck
{
public:
	SortIterator (SortPlan const * const plan);
	~SortIterator ();
	// The object itself is not part of the measured working set. Member
	// allocations that follow are.
	void * operator new (size_t const bytes);
	void operator delete (void * const pointer) noexcept;
	Record * next ();
	// The next output row is already materialized. bytes is its accounted size.
	InputPeek peekNext (uint64_t const room);

	// comparisonCount is one per key-tuple comparison made by this sort.
	// fieldComparisonCount is the number of columns those tuples examined.
	// A witness calling Record::compareKeys is not included in either.
	RowCount inputCount () const;
	RowCount outputCount () const;
	RowCount producedCount () const;
	uint64_t comparisonCount () const;
	uint64_t fieldComparisonCount () const;
    TierStorage const *storageTierState() const { return _tiers; }
	// Run generation is the in-memory sort of each batch, including a sort
	// that never spills. Merge comparisons are the later k-way merges.
	// Their sum is comparisonCount. Witness checks are in neither.
	uint64_t runGenerationComparisons () const { return _runGenComparisons; }
	uint64_t mergeComparisons () const { return _mergeComparisons; }
	// In-batch sortRows ranges, not initial disk runs.
	uint64_t adaptiveDetectComparisons () const { return _adaptiveDetect; }
	uint64_t adaptiveBoundaryComparisons () const { return _adaptiveBoundary; }
	uint64_t batchAscendingCount () const { return _batchAscending; }
	uint64_t batchStrictDescendingCount () const { return _batchStrictDescending; }
	uint64_t skippedMergeCount () const { return _skippedMerges; }
	// Cache subruns are in-memory sortRows partitions, not initial_disk_runs.
	uint64_t cacheSplitBatches () const { return _cacheSplitBatches; }
	uint64_t cacheSubrunCount () const { return _cacheSubruns; }
	uint64_t cacheMinSubrunRows () const { return _cacheMinSubrunRows; }
	uint64_t cacheMaxSubrunRows () const { return _cacheMaxSubrunRows; }
	uint64_t cacheWorksetBound () const { return _cacheWorksetBound; }
	uint64_t cacheInterLevels () const { return _cacheInterLevels; }
	uint64_t cacheAdaptiveBypass () const { return _cacheAdaptiveBypass; }
	uint64_t cacheFallbackCount () const { return _cacheFallbacks; }
	// Verified blocks and verify comparisons are only filled when the
	// CS764_CACHE_VERIFY observer is compiled in. Production builds leave
	// both at zero and do not pretend subruns were checked.
	uint64_t cacheVerifiedBlocks () const { return _cacheVerifiedBlocks; }
	uint64_t cacheVerifyComparisons () const { return _cacheVerifyComparisons; }
	uint64_t cacheLastBlockWidth () const { return _cacheLastBlockWidth; }
	// Equality checks at the final DISTINCT output. Not part of comparisonCount.
	uint64_t distinctComparisonCount () const { return _distinctComparisons; }
	// Grouping comparisons at the final COUNT output. Not part of comparisonCount.
	uint64_t groupComparisonCount () const { return _groupComparisons; }
	// Rows dropped because they repeated the previous full row. Known once
	// the ordered stream has been consumed.
	uint64_t removedCount () const { return _removed; }
	WitnessRun const * inputSummary () const { return _inputSummary; }
	WitnessRun const * sortedSummary () const;
	WitnessRun const * distinctSummary () const;
	WitnessRun const * aggregateSummary () const;
	// Sorted runs written before any merge. Zero when the input stayed in memory.
	uint64_t initialRunCount () const { return _initialRuns; }
	// A round is one pass that merges at least one group of two or more runs.
	// The final pass counts when it merges two or more runs into next ().
	// Streaming a single run, or not spilling, is zero rounds.
	uint64_t mergeRoundCount () const { return _mergeRounds; }
	// Most runs opened together. fanInLimit is the maximum the budget allows.
	uint64_t fanIn () const { return _fanIn; }
	uint64_t fanInLimit () const { return _fanInLimit; }
	// Intermediate passes reserve a writer. The final stream does not.
	uint64_t intermediateFanIn () const { return _intermediateFanIn; }
	uint64_t tempBytesWritten () const { return _bytesWritten; }
	uint64_t serializedRunBytes () const { return _runDataWrite; }
	uint64_t choiceSpillRows () const { return _choiceSpillRows; }
	uint64_t choiceKeepRows () const { return _choiceKeepRows; }
	uint64_t tempBytesRead () const { return _bytesRead; }
	uint64_t residentRows () const { return _residentRows; }
	uint64_t residentBytes () const { return _residentBytes; }
	uint64_t initialDiskRows () const { return _initialDiskRows; }
	uint64_t initialDiskBytes () const { return _initialDiskBytes; }
	uint64_t initialMinRows () const { return _initialMinRows; }
	uint64_t initialMaxRows () const { return _initialMaxRows; }
	uint64_t initialMinBytes () const { return _initialMinBytes; }
	uint64_t initialMaxBytes () const { return _initialMaxBytes; }
	uint64_t intermediateInRows () const { return _intermediateInRows; }
	uint64_t intermediateInBytes () const { return _intermediateInBytes; }
	uint64_t intermediateOutRows () const { return _intermediateOutRows; }
	uint64_t intermediateOutBytes () const { return _intermediateOutBytes; }
	uint64_t finalReadBytes () const { return _finalReadBytes; }
	uint64_t manifestBytesWritten () const { return _manifestWrite; }
	uint64_t manifestBytesRead () const { return _manifestRead; }
	uint64_t runDataBytesWritten () const { return _runDataWrite; }
	uint64_t runDataBytesRead () const { return _runDataRead; }
	uint64_t peakAccountedBytes () const { return _peakAccounted; }
	uint64_t memoryBudget () const;
	// accountedBytes() calls during build(), which is the load. Output is
	// not included. Used to show the load is not quadratic in the batch.
	uint64_t loadAccountedCalls () const { return _loadAccountedCalls; }
	static int liveCount ();
	static size_t loadPointerReallocations ();
private:
	struct SortExternal;

	void sortRows (std::vector<Record *> & rows, size_t const limit = ~(size_t) 0);
	// True when [0, n) was already ordered or strictly descending and no
	// auxiliary array was needed. A false return has already counted the
	// adjacent comparisons that ruled both shapes out.
	bool monotonicFastPath (std::vector<Record *> & rows, size_t const n);
	// Merge one adjacent pair [left, mid) with [mid, right) using the same
	// adaptive boundary rule as the original bottom-up loop.
	void mergeAdjacent (std::vector<Record *> & rows, std::vector<Record *> & aux,
			size_t const left, size_t const mid, size_t const right);
	// Bottom-up merges on [lo, hi) starting at startWidth. hi is exclusive.
	void mergeBottomUp (std::vector<Record *> & rows, std::vector<Record *> & aux,
			size_t const lo, size_t const hi, size_t const startWidth);
	// Largest power-of-two block size for cache partitioning, or 0 to keep
	// the original single-pass loop. Scans [0, n) once.
	size_t chooseCacheBlock (std::vector<Record *> const & rows, size_t const n,
			uint64_t & worksetBound, uint64_t & wholeWorkset);
	void applyDefect ();
	// Test defects edit the in-memory vector. A spilled run has no such
	// vector, so the streamed rows are pulled back only when a defect is set.
	void materializeDefect ();
	int compareRows (Record const & left, Record const & right);
	void mergeRange (std::vector<Record *> & rows, std::vector<Record *> & aux,
			size_t const left, size_t const mid, size_t const right);
	void printStats () const;
	void build ();
	bool charge (uint64_t const bytes);
	void releaseAccounted (uint64_t const bytes);
	void requireCharge (uint64_t const bytes, char const * const problem);
	bool fitsAt (uint64_t const base, uint64_t const extra) const;
	// incoming is a row already included in base but not yet stored in batch.
	// Zero means base describes only the rows the batch already holds.
	// projectionKnown carries that row's real key and output sizes. Those
	// sizes are not written into the batch. Without them, COUNT uses an
	// upper bound and does not treat that bound as the final refusal when
	// the caller has a measured projection instead.
	bool canAdd (Batch const & batch, uint64_t const base, bool const withWriter,
			uint64_t const incoming = 0, bool const projectionKnown = false,
			uint64_t const incomingKey = 0, uint64_t const incomingOutput = 0) const;
	// After the auxiliary array is gone, can this resident set open a COUNT
	// group and emit the first group change? PLAIN and DISTINCT always fit.
	// maxKey and maxOutput are the largest projected sizes in the set.
	bool countFinishFits (uint64_t const base, uint64_t const minRow,
			uint64_t const maxKey, uint64_t const maxOutput) const;
	bool incomingFits (Batch const & batch, uint64_t const bytes, bool const withWriter,
			bool const projectionKnown = false, uint64_t const incomingKey = 0,
			uint64_t const incomingOutput = 0) const;
	// Largest accounted size that incomingFits accepts. Zero when even an
	// empty addition does not.
	uint64_t maxIncoming (Batch const & batch, bool const withWriter) const;
	// True when every unread row fits on top of this batch without a writer
	// and, for COUNT, that whole set can still be aggregated. False when
	// they do not, or when the source cannot measure them.
	bool unreadFits (Batch const & batch, Iterator * const source);
	bool spillFits (Batch const & batch) const;
	size_t spillablePrefix (Batch const & batch) const;
	// Heap bytes the first spill will add for the temporary directory path.
	// Zero after that string has been created and charged.
	uint64_t directoryReserve () const;
	void commitRow (Batch & batch, Record * const row, uint64_t & seen);
	void spillBatch (Batch & batch, TempSpace & temps);
	size_t spillChunk (Batch const & batch, uint64_t const incoming,
			uint64_t const openRuns) const;
	void spillPrefix (Batch & batch, TempSpace & temps, size_t const count);
	void adoptResident (Batch & batch);
	void noteInitialRun (uint64_t const rows, uint64_t const bytes);
	void spillResidentPrefix (TempSpace & temps, size_t const count);
	void releasePointerBuffer (Batch & batch);
	void noteDirectory (TempSpace const & temps);
	uint64_t fanInFor (uint64_t const maxRecord) const;
	uint64_t cheapestReduceRows (TempSpace const & temps, uint64_t const excess,
			uint64_t const groupCap, uint64_t & readBytes);
	void mergeUntil (TempSpace & temps, uint64_t const maxRecord);
	void armTree (uint64_t maxRecord);
    int streamWinner () const;
    void syncOvcCounters (uint64_t comparisons, uint64_t fields);
	void mergeGroup (DiskRun const * const group, size_t const count,
			TempSpace & temps, DiskRun & produced);
	void streamRuns (TempSpace & temps, uint64_t const maxRecord);
	Record * pullSorted (bool & charged);
	Record * nextDistinct ();
	Record * nextCount ();
	Record * nextCountBody ();
	void releaseCountKey ();
	void adoptCountKey (Record * const key);
	void addGroupRow (Record const & row);
	Record * closeGroup (bool const atEnd);
	class OutputRow;
	Record * handoffCount (OutputRow & owned, bool const atEnd);
	void retainHold (Record const & row);
	void releaseHold ();
	void finishDistinct ();
	bool sameAsHold (Record const & row);
	// Every ordered row, including rows the reducer will drop.
	void observeOrdered (Record const & row);
	bool reducerDrops (Record const & row, int const fullCmp);
	Record * nextDistinctBody ();
	class OutputRow
	{
	public:
		OutputRow (SortIterator * const self, Record * const row, bool const charged);
		~OutputRow ();
		Record * get () const { return _row; }
		bool charged () const { return _charged; }
		void setCharged (bool const charged) { _charged = charged; }
		Record * handoff ();
	private:
		SortIterator * _self;
		Record * _row;
		bool _charged;
		OutputRow (OutputRow const &);
		OutputRow & operator = (OutputRow const &);
	};

	SortPlan const * const _plan;
	RowCount _consumed, _produced, _output;
	uint64_t _comparisons;
	uint64_t _fieldComparisons;
	uint64_t _runGenComparisons;
	uint64_t _mergeComparisons;
	uint64_t _adaptiveDetect;
	uint64_t _adaptiveBoundary;
	uint64_t _batchAscending;
	uint64_t _batchStrictDescending;
	uint64_t _skippedMerges;
	bool _adaptiveEnabled;
	bool _cacheRunsEnabled;
    bool _readAheadEnabled, _streamFailed;
    char const * _readAheadFallback;
    ReadAheadStats _readAheadStats;
    bool _ovcRequested, _ovcControl;
    OvcTree * _ovc;
    OvcStats _ovcStats;
    char const * _ovcFallback;
    uint64_t _ovcBytes;
public:
    uint64_t offsetValueComparisons () const { return _ovcStats.comparisons(); }
private:
	uint64_t _cacheSplitBatches;
	uint64_t _cacheSubruns;
	uint64_t _cacheMinSubrunRows;
	uint64_t _cacheMaxSubrunRows;
	uint64_t _cacheWorksetBound;
	uint64_t _cacheInterLevels;
	uint64_t _cacheAdaptiveBypass;
	uint64_t _cacheFallbacks;
	uint64_t _cacheVerifiedBlocks;
	uint64_t _cacheVerifyComparisons;
	uint64_t _cacheLastBlockWidth;
	// Last fallback reason code: 0 none, 1 CACHE_SIZE 0, 2 row too large,
	// 3 cannot form two rows. Fixed-size summary only.
	int _cacheLastFallback;
	uint64_t _initialRuns;
	uint64_t _mergeRounds;
	uint64_t _fanIn;
	uint64_t _fanInLimit;
	uint64_t _intermediateFanIn;
	uint64_t _bytesWritten;
	uint64_t _fwriteBytes;
	uint64_t _bytesRead;
	uint64_t _choiceSpillRows;
	uint64_t _choiceKeepRows;
	uint64_t _residentRows;
	uint64_t _residentBytes;
	uint64_t _initialDiskRows;
	uint64_t _initialDiskBytes;
	uint64_t _initialMinRows;
	uint64_t _initialMaxRows;
	uint64_t _initialMinBytes;
	uint64_t _initialMaxBytes;
	uint64_t _intermediateInRows;
	uint64_t _intermediateInBytes;
	uint64_t _intermediateOutRows;
	uint64_t _intermediateOutBytes;
	uint64_t _finalReadBytes;
	uint64_t _manifestRead;
	uint64_t _manifestWrite;
	uint64_t _runDataRead;
	uint64_t _runDataWrite;
	uint64_t _distinctComparisons;
	uint64_t _removed;
	uint64_t _holdBytes;
	WitnessRun _sortedRun;
	WitnessRun _distinctRun;
	Record * _hold;
	Record * _emitNext;
	bool _emitCharged;
	bool _distinctFinished;
	bool _defectUsed;
	// Previous ordered row's fingerprint. Not the reducer's hold.
	bool _observed;
	uint64_t _observedHash1;
	uint64_t _observedHash2;
	uint64_t _accounted;
	uint64_t _peakAccounted;
    TierStorage *_tiers;
    bool _tiersRequested;
    void finishTierStorage();
	uint64_t _dirAccounted;
	bool _dirNoted;
	bool _countingMerge;
	std::vector<Record *> _rows;
	std::vector<Record *> _residentHold;
	uint64_t _residentOrder;
	uint64_t _residentPointerBytes;
	WitnessRun * _inputSummary;
	SortExternal * _external;
	CountObserve _obs;
	WitnessRun _aggregateRun;
	Record * _countKey;
	uint64_t _countKeyBytes;
	uint64_t _groupComparisons;
	uint64_t _groupCount;
	uint64_t _groupRows;
	int _groupsEmitted;
	bool _countOpen;
	bool _countEof;
	bool _countFaultUsed;
	uint64_t _loadAccountedCalls;
	// Sorts a caller-owned pointer range. Does not take those records.
	friend void exerciseSortRange (SortIterator & iterator,
			std::vector<Record *> & rows, size_t const limit);
}; // class SortIterator

// Test hook for prefix sorting. It calls sortRows on [0, limit) only.
void exerciseSortRange (SortIterator & iterator,
		std::vector<Record *> & rows, size_t const limit);
