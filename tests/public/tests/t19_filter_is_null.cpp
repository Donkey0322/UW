// t19_filter_is_null: filter on NULL
//
// keep the rows whose id is NULL
//
// columns are positions: students (0 id, 1 name, 2 year).

#include "TestPlans.h"

namespace cs764_tests {

static Plan * Query ()
{
	Plan * result = new WitnessPlan (new FilterPlan (new WitnessPlan (new ScanPlan ("data/students.tsv")), 0, IS_NULL, ""));
	return new WritePlan (result, "out/t19_filter_is_null.tsv");
}

Test const test = { "t19_filter_is_null", "filter on NULL", Query, {} };

}  // namespace cs764_tests
