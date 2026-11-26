// Project-owned mapping; the vendored adapter is unchanged.
// EnginePlans.h: the adapter between the tests and your engine.
//
// The tests construct ScanPlan, SortPlan, MergeJoinPlan, ... with the
// constructors below (PlanTypes.h explains the arguments).  This file maps
// each one directly onto your class of the same name and constructor.  If
// your engine differs, change the mapping here: another class name, other
// arguments, a conversion.  It may only translate; every row must come from
// your operators.
#pragma once

// the optional plan (extra credit): set to 1 if your engine has it
#define CS764_HAS_HASH_JOIN 1

#include "Iterator.h"   // your engine's headers, named as in the starter
#include "Scan.h"
#include "Sort.h"
#include "InStream.h"
#include "MergeJoin.h"
#include "Filter.h"
#include "Witness.h"
#include "Write.h"
#if CS764_HAS_HASH_JOIN
#include "HashJoin.h"
#endif
#include "PlanTypes.h"

namespace cs764_tests {

class ScanPlan : public ::ScanPlan
{
public:
	explicit ScanPlan (char const * path) : ::ScanPlan (path) {}                      // a TSV table
	ScanPlan (unsigned long count, unsigned size) : ::ScanPlan (count, size) {}       // generated rows
};

class SortPlan : public ::SortPlan
{
public:
	SortPlan (Plan * input, std::vector<int> const & keys, SortMode mode = PLAIN, int counted = ALL_ROWS)
		: ::SortPlan (input, keys, mode, counted) {}
};

class InStreamPlan : public ::InStreamPlan
{
public:
	InStreamPlan (Plan * input, std::vector<int> const & keys, SortMode mode, int counted = ALL_ROWS)
		: ::InStreamPlan (input, keys, mode, counted) {}
};

class MergeJoinPlan : public ::MergeJoinPlan
{
public:
	MergeJoinPlan (Plan * left, Plan * right, std::vector<int> const & leftKeys, std::vector<int> const & rightKeys,
			JoinType type = INNER)
		: ::MergeJoinPlan (left, right, leftKeys, rightKeys, type) {}
	MergeJoinPlan (Plan * left, Plan * right, SetType type)                         // set operations
		: ::MergeJoinPlan (left, right, type) {}
};

class FilterPlan : public ::FilterPlan
{
public:
	FilterPlan (Plan * input, int column, Op op, char const * value)
		: ::FilterPlan (input, column, op, value) {}
};

class WitnessPlan : public ::WitnessPlan
{
public:
	explicit WitnessPlan (Plan * input) : ::WitnessPlan (input) {}                   // checks the plan inside
};

class WritePlan : public ::WritePlan
{
public:
	WritePlan (Plan * input, char const * path) : ::WritePlan (input, path) {}        // a TSV result
};

// ---- the optional plan --------------------------------------------------------
//
// HashJoinPlan: a join on inputs that are not sorted, with the arguments of
// MergeJoinPlan.  Without it, the class below throws Unsupported: a test that
// builds it is then reported UNSUPPORTED, not failed.

#if CS764_HAS_HASH_JOIN
class HashJoinPlan : public ::HashJoinPlan
{
public:
	HashJoinPlan (Plan * left, Plan * right, std::vector<int> const & leftKeys, std::vector<int> const & rightKeys,
			JoinType type = INNER)
		: ::HashJoinPlan (left, right, leftKeys, rightKeys, type) {}
};
#else
class HashJoinPlan : public Plan
{
public:
	HashJoinPlan (Plan *, Plan *, std::vector<int> const &, std::vector<int> const &, JoinType = INNER)
		{ throw Unsupported ("this engine has no HashJoinPlan"); }
	Iterator * init () const { return NULL; }
};
#endif

}  // namespace cs764_tests
