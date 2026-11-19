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
	bool _wholeRecord;
	std::vector<int> _keys;
	Record * _previous;
	bool _verified;
	bool _failed;
}; // class WitnessIterator
