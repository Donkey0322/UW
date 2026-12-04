// t03_sort_compound_key: sort on a two-column key
//
// sort on year, then name
//
// columns are positions: students (0 id, 1 name, 2 year).

#include "TestPlans.h"

namespace cs764_tests {

static Plan * Query ()
{
	Plan * result = new WitnessPlan (new SortPlan (new WitnessPlan (new ScanPlan ("data/students.tsv")), {2, 1}));
	return new WritePlan (result, "out/t03_sort_compound_key.tsv");
}

Test const test = { "t03_sort_compound_key", "sort on a two-column key", Query, {2, 1} };

}  // namespace cs764_tests
