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
}; // class DistinctCheck

// Adds Record::fingerprint to the sums. The fingerprint is the encoded row
// (kind, column count, NULL tags, lengths, bytes) and does not allocate a
// copy of that encoding.
void witnessMixRow (Record const & row, uint64_t & sum1, uint64_t & sum2);

class WitnessPlan : public Plan
{
	friend class WitnessIterator;
public:
	WitnessPlan (Plan * const input);
	~WitnessPlan ();
	Iterator * init () const;
	int columnCount () const;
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
	~WitnessIterator ();
	Record * next ();
	// Forwards to the child. Does not copy a row and does not advance.
	InputPeek peekNext (uint64_t const room);
	bool forEachRemainingSize (bool (* accept) (uint64_t bytes, void * arg),
			void * arg);
	Iterator * input () const { return _input; }
	// This execution only. Independent of WitnessPlan::sortVerified ().
	bool sortVerified () const { return _verified; }
	// A copy of the rows this execution has emitted so far. The caller owns it.
	WitnessRun * releaseRun ();
private:
	void verify ();
	void addEmitted (Record const & row);

	WitnessPlan const * const _plan;
	int const _epoch;
	Iterator * const _input;
	WitnessRun _run;
	WitnessRun const * _inputRun;
	bool _checking;
	bool _distinct;
	bool _wholeRecord;
	std::vector<int> _keys;
	Record * _previous;
	bool _verified;
	bool _failed;
}; // class WitnessIterator
