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

class Iterator
{
public:
	Iterator ();
	virtual ~Iterator ();
	void run ();
	virtual Record * next () = 0;  // NULL when exhausted; caller owns the record
	virtual void commit ();  // after a full run; may throw PlanError, never from a destructor
private:
	RowCount _count;
}; // class Iterator
