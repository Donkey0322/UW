// t13_left_semi_join: left semi join
//
// the students with an enrollment, each once
//
// columns are positions: students (0 id, 1 name, 2 year); enrollment (0 id, 1 no, 2 grade).

#include "TestPlans.h"

namespace cs764_tests {

static Plan * Query ()
{
	Plan * students = new WitnessPlan (new SortPlan (new WitnessPlan (new ScanPlan ("data/students.tsv")), {0}));
	Plan * enrollment = new WitnessPlan (new SortPlan (new WitnessPlan (new ScanPlan ("data/enrollment.tsv")), {0}));
	Plan * result = new WitnessPlan (new MergeJoinPlan (students, enrollment, {0}, {0}, LEFT_SEMI));
	return new WritePlan (result, "out/t13_left_semi_join.tsv");
}

Test const test = { "t13_left_semi_join", "left semi join", Query, {} };

}  // namespace cs764_tests
