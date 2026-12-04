// t16_intersect: intersect
//
// each row in both tables, once
//
// columns are positions: left_set (0 x, 1 y); right_set (0 x, 1 y).

#include "TestPlans.h"

namespace cs764_tests {

static Plan * Query ()
{
	Plan * left = new WitnessPlan (new SortPlan (new WitnessPlan (new ScanPlan ("data/left_set.tsv")), {0, 1}));
	Plan * right = new WitnessPlan (new SortPlan (new WitnessPlan (new ScanPlan ("data/right_set.tsv")), {0, 1}));
	Plan * result = new WitnessPlan (new MergeJoinPlan (left, right, INTERSECT));
	return new WritePlan (result, "out/t16_intersect.tsv");
}

Test const test = { "t16_intersect", "intersect", Query, {} };

}  // namespace cs764_tests
