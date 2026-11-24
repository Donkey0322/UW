// t17_difference: difference
//
// each row of the left table not in the right one, once
//
// columns are positions: left_set (0 x, 1 y); right_set (0 x, 1 y).

#include "TestPlans.h"

namespace cs764_tests {

static Plan * Query ()
{
	Plan * left = new WitnessPlan (new SortPlan (new WitnessPlan (new ScanPlan ("data/left_set.tsv")), {0, 1}));
	Plan * right = new WitnessPlan (new SortPlan (new WitnessPlan (new ScanPlan ("data/right_set.tsv")), {0, 1}));
	Plan * result = new WitnessPlan (new MergeJoinPlan (left, right, DIFFERENCE));
	return new WritePlan (result, "out/t17_difference.tsv");
}

Test const test = { "t17_difference", "difference", Query, {} };

}  // namespace cs764_tests
