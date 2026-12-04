// t18_filter_eq: filter on equality
//
// keep the rows where name = 'Ann' ('Anna' is another value)
//
// columns are positions: students (0 id, 1 name, 2 year).

#include "TestPlans.h"

namespace cs764_tests {

static Plan * Query ()
{
	Plan * result = new WitnessPlan (new FilterPlan (new WitnessPlan (new ScanPlan ("data/students.tsv")), 1, EQ, "Ann"));
	return new WritePlan (result, "out/t18_filter_eq.tsv");
}

Test const test = { "t18_filter_eq", "filter on equality", Query, {} };

}  // namespace cs764_tests
