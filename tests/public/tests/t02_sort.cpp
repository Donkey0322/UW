// t02_sort: sort on one column
//
// sort on id: the other columns move along
//
// columns are positions: students (0 id, 1 name, 2 year).

#include "TestPlans.h"

namespace cs764_tests {

static Plan * Query ()
{
	Plan * result = new WitnessPlan (new SortPlan (new WitnessPlan (new ScanPlan ("data/students.tsv")), {0}));
	return new WritePlan (result, "out/t02_sort.tsv");
}

Test const test = { "t02_sort", "sort on one column", Query, {0} };

}  // namespace cs764_tests
