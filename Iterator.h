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
private:
}; // class Plan

class Iterator
{
public:
	Iterator ();
	virtual ~Iterator ();
	void run ();
	virtual Record * next () = 0;  // NULL when exhausted; caller owns the record
private:
	RowCount _count;
}; // class Iterator
