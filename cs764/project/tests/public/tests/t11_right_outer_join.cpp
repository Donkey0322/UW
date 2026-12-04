// t11_right_outer_join: right outer merge join
//
// every enrollment, NULL for a missing student
//
// columns are positions: students (0 id, 1 name, 2 year); enrollment (0 id, 1 no, 2 grade).

#include "TestPlans.h"

namespace cs764_tests {

static Plan * Query ()
{
	Plan * students = new WitnessPlan (new SortPlan (new WitnessPlan (new ScanPlan ("data/students.tsv")), {0}));
	Plan * enrollment = new WitnessPlan (new SortPlan (new WitnessPlan (new ScanPlan ("data/enrollment.tsv")), {0}));
	Plan * result = new WitnessPlan (new MergeJoinPlan (students, enrollment, {0}, {0}, RIGHT_OUTER));
	return new WritePlan (result, "out/t11_right_outer_join.tsv");
}

Test const test = { "t11_right_outer_join", "right outer merge join", Query, {} };

}  // namespace cs764_tests
