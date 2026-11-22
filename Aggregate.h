#pragma once

#include <stdint.h>
#include <vector>

#include "Record.h"
#include "Witness.h"

// Faults change only the reducer. The observer does not read them.
enum CountFault
{
	CountFaultNone = 0,
	CountFaultMergeFirst,
	CountFaultCountNulls,
	CountFaultRetarget,
	CountFaultOmitZero,
	CountFaultOmitLast,
	CountFaultMutate,
	CountFaultRepeat,
	CountFaultDisorder,
	CountFaultOverflow
};

// Independent view of the raw ordered stream. One open group: a projection
// fingerprint, the running FNV state of that group's output prefix, and a
// counter. It does not keep the rows or the reducer's count.
struct CountObserve
{
	bool open;
	uint64_t proj1;
	uint64_t proj2;
	uint64_t prefix1;
	uint64_t prefix2;
	uint64_t count;

	CountObserve ()
		: open (false), proj1 (0), proj2 (0), prefix1 (0), prefix2 (0), count (0) {}
};

void requireCountPlan (std::vector<int> const & keys, int const counted,
		int const columns);
std::vector<int> countOutputKeys (size_t const groups);

// Every raw row. Seals the previous expected group when the full grouping
// key changes. NULL handling follows COUNT(*) or COUNT(column), never a fault.
void countObserveRow (CountObserve & obs, Record const & row,
		std::vector<int> const & keys, int const counted, WitnessRun & sorted,
		WitnessRun & aggregate);

// Seal the last group and publish both summaries. A failed observe stays
// incomplete.
void countObserveFinish (CountObserve & obs, WitnessRun & sorted, WitnessRun & aggregate);

// 0 is the same group. <0 means raw sorts after the open group. >0 means the
// raw row is out of order. MergeFirst compares only the first grouping key.
// One call is one grouping comparison.
int countClassify (Record const & projected, Record const & raw,
		std::vector<int> const & keys, CountFault const fault);

bool countRowContributes (Record const & row, int const counted, CountFault const fault);
void bumpCount (uint64_t & count);

// Key columns only, in key order, as a TSV record. Fixed input becomes one
// non-NULL text field. Throws bad_alloc when the clone-failure hook is armed.
Record * countProject (Record const & row, std::vector<int> const & keys);

// Grouping columns followed by the decimal count. Does not consume `projected`.
Record * countMakeOutput (Record const & projected, uint64_t const count);

uint64_t countShown (uint64_t const count, CountFault const fault, int const index);
bool countSkip (uint64_t const count, CountFault const fault, bool const atEnd);
