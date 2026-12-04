#pragma once

#include <vector>

#include "Iterator.h"

// What an operator shows the witness wrapped around its output.
// SortPlan implements this. The witness does not re-sort and does not keep
// the input rows.
class WitnessedOperator
{
public:
	virtual ~WitnessedOperator () {}
	virtual bool checksSortedOutput () const = 0;
	virtual std::vector<int> const & sortedKeys () const = 0;
	virtual bool sortsWholeRecord () const = 0;
	virtual Plan * sortedInput () const = 0;
	// DISTINCT drops duplicate rows. PLAIN does not.
	virtual bool removesDuplicates () const = 0;
	// COUNT replaces each group with one aggregate row.
	virtual bool aggregates () const = 0;
}; // class WitnessedOperator

// One execution's fingerprint. A few integers, not the rows themselves.
// Two runs of the same plan do not share one of these.
struct WitnessRun
{
	uint64_t sum1;
	uint64_t sum2;
	uint64_t count;
	bool complete;
	bool failed;

	WitnessRun ()
		: sum1 (0), sum2 (0), count (0), complete (false), failed (false) {}
}; // struct WitnessRun

// Summaries an operator publishes for the witness wrapped around its output.
// inputSummary is the child witness's multiset. sortedSummary is every row
// of the ordered stream, including rows that DISTINCT will drop.
// distinctSummary counts adjacent unique rows of that same stream. Its
// previous-row state is the fingerprint of the previous ordered row, not
// the reducer's keep-or-drop result, and it is not a copy of the output.
class DistinctCheck
{
public:
	virtual ~DistinctCheck () {}
	virtual WitnessRun const * inputSummary () const = 0;
	virtual WitnessRun const * sortedSummary () const = 0;
	virtual WitnessRun const * distinctSummary () const = 0;
	// Expected COUNT rows, sealed from the raw stream by an observer that
	// does not read the reducer. NULL when this operator is not COUNT.
	virtual WitnessRun const * aggregateSummary () const { return NULL; }
}; // class DistinctCheck

// What MergeJoin shows the witness wrapped around its output.
// expectedPairs is sealed from the raw inputs, not from the rows the
// reducer chose to emit. Paired joins store the cartesian product.
// SEMI and ANTI store one preserved row per input row, not m * n.
class JoinCheck
{
public:
	virtual ~JoinCheck () {}
	virtual int joinLeftColumns () const = 0;
	virtual WitnessRun const * expectedPairs () const = 0;
	// 0: left columns then right columns. 1: left rows only. 2: right rows only.
	virtual int joinOutputSide () const { return 0; }
	// DISTINCT union, intersect, or difference. The output is one full row,
	// not a pair and not a preserved join side. The fingerprint has no L/R tag.
	virtual bool joinChecksSet () const { return false; }
}; // class JoinCheck

// Filter output is not key-sorted and it is not a join. The observer fills
// both runs before the reducer keeps, drops, or changes a row. rawSummary
// is every input row. expectedPass is the rows that should survive, folded
// in input order. A fingerprint collision can still make two different
// sequences look alike.
class FilterCheck
{
public:
	virtual ~FilterCheck () {}
	virtual WitnessRun const * rawSummary () const = 0;
	virtual WitnessRun const * expectedPass () const = 0;
}; // class FilterCheck

// Adds Record::fingerprint to the sums. The fingerprint is the encoded row
// (kind, column count, NULL tags, lengths, bytes) and does not allocate a
// copy of that encoding.
void witnessMixRow (Record const & row, uint64_t & sum1, uint64_t & sum2);
// Fold one row hash into a summary. Multiplication before the xor keeps an
// off-by-one in one row from cancelling an opposite off-by-one in another.
void witnessAccumulate (uint64_t & sum1, uint64_t & sum2,
		uint64_t const hash1, uint64_t const hash2);

class WitnessPlan : public Plan
{
	friend class WitnessIterator;
public:
	WitnessPlan (Plan * const input);
	~WitnessPlan ();
	Iterator * init () const;
	int columnCount () const;
	PlanRecordKind recordKind () const { return _input->recordKind (); }
	// The most recently created iterator only. An older iterator finishing
	// does not mark a newer, unfinished iterator as verified.
	// False after init, after a partial consume, and after a failed check.
	bool sortVerified () const { return _sortVerified; }
private:
	Plan * const _input;
	mutable int _epoch;
	mutable bool _sortVerified;
}; // class WitnessPlan

class WitnessIterator : public Iterator
{
public:
	WitnessIterator (WitnessPlan const * const plan, int const epoch);
    void *operator new(size_t bytes);
    void operator delete(void *pointer) noexcept;
	~WitnessIterator ();
	Record * next ();
	// Forwards to the child. Does not copy a row and does not advance.
	InputPeek peekNext (uint64_t const room);
	bool forEachRemainingSize (bool (* accept) (RowPreview const & row, void * arg),
			void * arg);
	bool measureCountProjection (int const * const keys, int const keyCount,
			uint64_t & keyBytes, uint64_t & outputBytes);
	Iterator * input () const { return _input; }
	// This execution only. Independent of WitnessPlan::sortVerified ().
	bool sortVerified () const { return _verified; }
	// A copy of the rows this execution has emitted so far. The caller owns it.
	WitnessRun * releaseRun ();
	// The run this execution has emitted. Valid while the iterator exists.
	WitnessRun const & emittedRun () const { return _run; }
private:
	void verify ();
	void addEmitted (Record const & row);

	WitnessPlan const * const _plan;
	int const _epoch;
	// Assigned only after construction succeeds. A throw before that leaves this
	// null; the constructor's guard deletes the child, because this destructor
	// does not run.
	Iterator * _input;
	WitnessRun _run;
	// Non-commutative fold of COUNT output rows. The published _run stays a
	// commutative multiset so a sort above this witness can check it.
	uint64_t _fold1;
	uint64_t _fold2;
	WitnessRun const * _inputRun;
	JoinCheck const * _join;
	FilterCheck const * _filter;
	bool _checking;
	bool _distinct;
	bool _aggregate;
	bool _wholeRecord;
	std::vector<int> _keys;
	Record * _previous;
	bool _verified;
	bool _failed;
}; // class WitnessIterator
