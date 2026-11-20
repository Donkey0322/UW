#pragma once

#include "defs.h"
#include "Record.h"

typedef uint64_t RowCount;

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

	static InputPeek eof ()
	{
		InputPeek peek;
		peek.kind = InputPeekEof;
		peek.bytes = 0;
		return peek;
	}
	static InputPeek known (uint64_t const bytes)
	{
		InputPeek peek;
		peek.kind = InputPeekKnown;
		peek.bytes = bytes;
		return peek;
	}
	static InputPeek unknown ()
	{
		InputPeek peek;
		peek.kind = InputPeekUnknown;
		peek.bytes = 0;
		return peek;
	}
	static InputPeek needRoom ()
	{
		InputPeek peek;
		peek.kind = InputPeekNeedRoom;
		peek.bytes = 0;
		return peek;
	}
}; // struct InputPeek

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
	virtual bool forEachRemainingSize (bool (* accept) (uint64_t bytes, void * arg),
			void * arg);
	virtual void commit ();  // after a full run; may throw PlanError, never from a destructor
private:
	RowCount _count;
}; // class Iterator
