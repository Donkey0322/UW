#pragma once

#include <string>

#include "Iterator.h"
#include "PlanTypes.h"
#include "Witness.h"

class FilterPlan : public Plan
{
	friend class FilterIterator;
public:
	FilterPlan (Plan * const input, int const column, Op const op,
			char const * const value);
	// code is the same numbering as Op. An out-of-range code is rejected
	// before it is stored, so the check does not load an invalid Op.
	FilterPlan (Plan * const input, int const column, int const code,
			char const * const value);
	~FilterPlan ();
	Iterator * init () const;
	int columnCount () const;
	PlanRecordKind recordKind () const { return _input->recordKind (); }
private:
	Plan * const _input;
	int const _column;
	Op const _op;
	std::string _value;
}; // class FilterPlan

// Streams the child. A passing row is the child's original record.
// The literal is stored once on the plan. This iterator does not keep
// a copy of the input or the output.
class FilterIterator : public Iterator, public FilterCheck
{
public:
	FilterIterator (FilterPlan const * const plan, Iterator * const input);
	~FilterIterator ();
	void * operator new (size_t const bytes);
	void operator delete (void * const pointer) noexcept;
	Record * next ();
	// Known is one passing row already pulled, never the next child row.
	// Each child row is sized against room before it is read. A later
	// passing row is not pulled just because an earlier rejected row fit.
	// A child peek that is not a safe bound stays Unknown or NeedRoom.
	InputPeek peekNext (uint64_t const room);
	static int liveCount () { return _live; }
	uint64_t childReads () const { return _reads; }
	int peakLive () const { return _peakLive; }
	Iterator * input () const { return _input; }
	WitnessRun const * rawSummary () const { return & _raw; }
	WitnessRun const * expectedPass () const { return & _expected; }
private:
	void notePeak ();
	void observe (Record const & row);
	bool reducerKeeps (Record const & row) const;
	void seal ();

	FilterPlan const * const _plan;
	Iterator * const _input;
	bool _done;
	bool _failed;
	bool _preskipped;
	bool _droppedPass;
	bool _keptFail;
	uint64_t _reads;
	int _peakLive;
	Record * _repeat;
	Record * _holdLast;
	Record * _holdSwap;
	Record * _ready;
	WitnessRun _raw;
	WitnessRun _expected;
	static int _live;
}; // class FilterIterator
