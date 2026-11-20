#pragma once

#include <vector>

#include "PlanTypes.h"
#include "Witness.h"

enum InStreamDefect
{
	InStreamOk,
	InStreamOmit,
	InStreamRepeat,
	InStreamMutate,
	InStreamDisorder,
	// Classification only. The expected unique summary does not read this.
	InStreamFirstColumn
};

class InStreamPlan : public Plan, public WitnessedOperator
{
	friend class InStreamIterator;
public:
	InStreamPlan (Plan * const input, std::vector<int> const & keys,
			SortMode const mode, int const counted = ALL_ROWS);
	~InStreamPlan ();
	Iterator * init () const;
	int columnCount () const;
	void setDefect (InStreamDefect const defect) { _defect = defect; }

	bool checksSortedOutput () const { return _mode == DISTINCT; }
	std::vector<int> const & sortedKeys () const { return _keys; }
	bool sortsWholeRecord () const { return false; }
	Plan * sortedInput () const { return _input; }
	bool removesDuplicates () const { return _mode == DISTINCT; }
private:
	Plan * const _input;
	std::vector<int> const _keys;
	SortMode const _mode;
	int const _counted;
	InStreamDefect _defect;
}; // class InStreamPlan

// One previous row. The hold is replaced when the row changes and freed at
// EOF, on destruction, and when next () throws. It does not grow with the
// input. This operator does not use SortIterator's MEMORY_SIZE ledger.
class InStreamIterator : public Iterator, public DistinctCheck
{
public:
	InStreamIterator (InStreamPlan const * const plan);
	~InStreamIterator ();
	Record * next ();
	Iterator * input () const { return _input; }
	// The next output is not the child's next row when that row is a duplicate.
	InputPeek peekNext (uint64_t const room);
	RowCount inputCount () const { return _read; }
	RowCount outputCount () const { return _emitted; }
	uint64_t comparisonCount () const { return _comparisons; }
	uint64_t removedCount () const { return _removed; }
	// 0 or 1 in normal operation. A repeat defect may hold one extra row.
	size_t bufferedRows () const;
	WitnessRun const * inputSummary () const { return _inputSummary; }
	WitnessRun const * sortedSummary () const { return & _sortedRun; }
	WitnessRun const * distinctSummary () const { return & _distinctRun; }
private:
	void finishInput ();
	Record * takeRepeat ();
	void observeOrdered (Record const & row);
	bool reducerDrops (Record const & row, int const fullCmp);
	Record * readDistinct ();

	InStreamPlan const * const _plan;
	Iterator * _input;
	Record * _hold;
	Record * _emitNext;
	WitnessRun * _inputSummary;
	WitnessRun _sortedRun;
	WitnessRun _distinctRun;
	RowCount _read;
	RowCount _emitted;
	uint64_t _comparisons;
	uint64_t _removed;
	bool _finished;
	bool _defectUsed;
	// Previous input row's fingerprint. Not the reducer's hold.
	bool _observed;
	uint64_t _observedHash1;
	uint64_t _observedHash2;
}; // class InStreamIterator
