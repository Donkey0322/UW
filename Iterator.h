#pragma once

#include "defs.h"
#include "Record.h"

typedef uint64_t RowCount;

enum PlanRecordKind { PlanRecordsUnknown, PlanRecordsFixed, PlanRecordsTsv };

class Plan
{
	friend class Iterator;
public:
	Plan ();
	virtual ~Plan ();
	virtual class Iterator * init () const = 0;
	// TSV tables report their header width. Fixed-length input reports 1.
	// Plans that do not know a width report -1.
	virtual int columnCount () const;
	// Unknown sources are checked on their first returned Record.
	virtual PlanRecordKind recordKind () const { return PlanRecordsUnknown; }
private:
}; // class Plan

// What the next record costs, learned before that record is handed over.
// Known: bytes is a safe upper bound on accountedBytes(). The source may
// retain that one row only when the bound fits in the room it was offered.
// Eof: nothing follows. Unknown: the source cannot say. NeedRoom: a row
// follows, but learning its size would retain more than room.
enum InputPeekKind
{
	InputPeekEof,
	InputPeekKnown,
	InputPeekUnknown,
	InputPeekNeedRoom
};

struct InputPeek
{
	InputPeekKind kind;
	uint64_t bytes;
	// Per-column string heaps of this row. NULL until a source measured
	// them. The pointer stays valid until the next call on that iterator.
	uint64_t const * columnHeap;
	int columns;
	bool heapsKnown;
	bool layoutKnown;
	bool tsv;

	static void clearLayout (InputPeek & peek)
	{
		peek.columnHeap = NULL;
		peek.columns = 0;
		peek.heapsKnown = false;
		peek.layoutKnown = false;
		peek.tsv = false;
	}
	// heaps has one entry per column. A null column is zero. tsv is false
	// for a fixed record, whose single heap is the payload string.
	void noteColumns (uint64_t const * const heaps, int const count, bool const isTsv)
	{
		columnHeap = heaps;
		columns = count;
		heapsKnown = heaps != NULL  &&  count > 0;
		layoutKnown = true;
		tsv = isTsv;
	}

	static InputPeek eof ()
	{
		InputPeek peek;
		peek.kind = InputPeekEof;
		peek.bytes = 0;
		clearLayout (peek);
		return peek;
	}
	static InputPeek known (uint64_t const bytes)
	{
		InputPeek peek;
		peek.kind = InputPeekKnown;
		peek.bytes = bytes;
		clearLayout (peek);
		return peek;
	}
	static InputPeek unknown ()
	{
		InputPeek peek;
		peek.kind = InputPeekUnknown;
		peek.bytes = 0;
		clearLayout (peek);
		return peek;
	}
	static InputPeek needRoom ()
	{
		InputPeek peek;
		peek.kind = InputPeekNeedRoom;
		peek.bytes = 0;
		clearLayout (peek);
		return peek;
	}
}; // struct InputPeek

// One unread row, as a preview. columnHeap is valid only for the accept call.
struct RowPreview
{
	uint64_t bytes;
	uint64_t const * columnHeap;
	int columns;
	bool heapsKnown;
	bool layoutKnown;
	bool tsv;
}; // struct RowPreview

class Iterator
{
public:
	Iterator ();
	virtual ~Iterator ();
	void run ();
	virtual Record * next () = 0;  // NULL when exhausted; caller owns the record
	// room is the largest accounted size the caller can accept. The default
	// is Unknown and retains nothing. A peek does not consume the row.
	virtual InputPeek peekNext (uint64_t const room);
	// Accounted size of each unread row, without retaining those rows and
	// without consuming them. accept returns false to stop. The default
	// cannot do this and returns false. True means the walk finished or
	// accept stopped it, and the source is back where it started.
	virtual bool forEachRemainingSize (bool (* accept) (RowPreview const & row, void * arg),
			void * arg);
	// Project the next row's COUNT key without handing the row over. The
	// source keeps the row. False when this iterator cannot do that. The
	// default cannot.
	virtual bool measureCountProjection (int const * const keys, int const keyCount,
			uint64_t & keyBytes, uint64_t & outputBytes);
	virtual void commit ();  // after a full run; may throw PlanError, never from a destructor
private:
	RowCount _count;
}; // class Iterator
