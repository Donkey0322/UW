#pragma once

#include <vector>

#include "PlanTypes.h"
#include "Witness.h"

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
	// Comparisons of the iterator this plan finished most recently.
	// Witness checks are not included. A second init replaces this number
	// only when that iterator is destroyed.
	uint64_t finishedComparisonCount () const { return _finishedComparisons; }

	// Test hook. Official plans leave this at SortOk. It changes the rows
	// after the real sort, so a witness can be shown a broken result.
	void setDefect (SortDefect const defect) { _defect = defect; }

	bool checksSortedOutput () const { return true; }
	std::vector<int> const & sortedKeys () const { return _keys; }
	bool sortsWholeRecord () const { return _legacy; }
	Plan * sortedInput () const { return _input; }
	bool removesDuplicates () const { return _mode == DISTINCT; }
private:
	Plan * const _input;
	std::vector<int> const _keys;
	SortMode const _mode;
	int const _counted;
	bool const _legacy;
	SortDefect _defect;
	mutable uint64_t _finishedComparisons;
	mutable uint64_t _finishedFieldComparisons;
}; // class SortPlan

class SortIterator : public Iterator, public DistinctCheck
{
public:
	SortIterator (SortPlan const * const plan);
	~SortIterator ();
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
	// Run generation is the in-memory sort of each batch, including a sort
	// that never spills. Merge comparisons are the later k-way merges.
	// Their sum is comparisonCount. Witness checks are in neither.
	uint64_t runGenerationComparisons () const { return _runGenComparisons; }
	uint64_t mergeComparisons () const { return _mergeComparisons; }
	// Equality checks at the final DISTINCT output. Not part of comparisonCount.
	uint64_t distinctComparisonCount () const { return _distinctComparisons; }
	// Rows dropped because they repeated the previous full row. Known once
	// the ordered stream has been consumed.
	uint64_t removedCount () const { return _removed; }
	WitnessRun const * inputSummary () const { return _inputSummary; }
	WitnessRun const * sortedSummary () const;
	WitnessRun const * distinctSummary () const;
	// Sorted runs written before any merge. Zero when the input stayed in memory.
	uint64_t initialRunCount () const { return _initialRuns; }
	// A round is one pass that merges at least one group of two or more runs.
	// The final pass counts when it merges two or more runs into next ().
	// Streaming a single run, or not spilling, is zero rounds.
	uint64_t mergeRoundCount () const { return _mergeRounds; }
	// Most runs opened together. fanInLimit is the maximum the budget allows.
	uint64_t fanIn () const { return _fanIn; }
	uint64_t fanInLimit () const { return _fanInLimit; }
	uint64_t tempBytesWritten () const { return _bytesWritten; }
	uint64_t tempBytesRead () const { return _bytesRead; }
	uint64_t peakAccountedBytes () const { return _peakAccounted; }
	uint64_t memoryBudget () const;
	static int liveCount ();
	static size_t loadPointerReallocations ();
private:
	struct SortExternal;

	void sortRows (std::vector<Record *> & rows);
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
	bool canAdd (Batch const & batch, uint64_t const base, bool const withWriter) const;
	bool incomingFits (Batch const & batch, uint64_t const bytes, bool const withWriter) const;
	// Largest accounted size that incomingFits accepts. Zero when even an
	// empty addition does not.
	uint64_t maxIncoming (Batch const & batch, bool const withWriter) const;
	// True when every unread row fits on top of this batch without a writer.
	// False when they do not, or when the source cannot measure them.
	bool unreadFits (Batch const & batch, Iterator * const source);
	bool spillFits (Batch const & batch) const;
	// Heap bytes the first spill will add for the temporary directory path.
	// Zero after that string has been created and charged.
	uint64_t directoryReserve () const;
	void commitRow (Batch & batch, Record * const row, uint64_t & seen);
	void spillBatch (Batch & batch, TempSpace & temps);
	void releasePointerBuffer (Batch & batch);
	void noteDirectory (TempSpace const & temps);
	uint64_t fanInFor (uint64_t const maxRecord) const;
	void mergeUntil (TempSpace & temps, uint64_t const maxRecord);
	void mergeGroup (DiskRun const * const group, size_t const count,
			TempSpace & temps, DiskRun & produced);
	void streamRuns (TempSpace & temps, uint64_t const maxRecord);
	Record * pullSorted (bool & charged);
	Record * nextDistinct ();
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
	uint64_t _initialRuns;
	uint64_t _mergeRounds;
	uint64_t _fanIn;
	uint64_t _fanInLimit;
	uint64_t _bytesWritten;
	uint64_t _bytesRead;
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
	uint64_t _dirAccounted;
	bool _dirNoted;
	bool _countingMerge;
	std::vector<Record *> _rows;
	WitnessRun * _inputSummary;
	SortExternal * _external;
}; // class SortIterator
