// t08_count_column: grouping: count (A) skips NULL
//
// select B, count (A) from grades group by B: a NULL A is not counted
//
// columns are positions: grades (0 B, 1 A).

#include "TestPlans.h"

namespace cs764_tests {

static Plan * Query ()
{
	Plan * result = new WitnessPlan (new SortPlan (new WitnessPlan (new ScanPlan ("data/grades.tsv")), {0}, COUNT, 1));
	return new WritePlan (result, "out/t08_count_column.tsv");
}

Test const test = { "t08_count_column", "grouping: count (A) skips NULL", Query, {0} };

}  // namespace cs764_tests
