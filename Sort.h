#pragma once

#include <vector>

#include "PlanTypes.h"
#include "Witness.h"

enum SortDefect
{
	SortOk,
	SortDisorder,
	SortDropLast,
	SortMutateNonKey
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

class SortIterator : public Iterator
{
public:
	SortIterator (SortPlan const * const plan);
	~SortIterator ();
	Record * next ();

	// comparisonCount is one per key-tuple comparison made by this sort.
	// fieldComparisonCount is the number of columns those tuples examined.
	// A witness calling Record::compareKeys is not included in either.
	RowCount inputCount () const;
	RowCount outputCount () const;
	RowCount producedCount () const;
	uint64_t comparisonCount () const;
	uint64_t fieldComparisonCount () const;
	static int liveCount ();
	static size_t loadPointerReallocations ();
	// Summary of the input witness drained by this execution, or NULL.
	// Owned here so it outlives that witness iterator. Not the rows.
	WitnessRun const * inputSummary () const { return _inputSummary; }
private:
	void sortRows ();
	void applyDefect ();
	int compareRows (Record const & left, Record const & right);
	void mergeRange (std::vector<Record *> & aux,
			size_t const left, size_t const mid, size_t const right);
	void printStats () const;

	SortPlan const * const _plan;
	RowCount _consumed, _produced, _output;
	uint64_t _comparisons;
	uint64_t _fieldComparisons;
	std::vector<Record *> _rows;
	WitnessRun * _inputSummary;
}; // class SortIterator
