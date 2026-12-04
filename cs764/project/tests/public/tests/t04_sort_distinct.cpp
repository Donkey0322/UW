// t04_sort_distinct: in-sort duplicate removal
//
// select distinct * from orders, inside the sort
//
// columns are positions: orders (0 cust, 1 item, 2 qty).

#include "TestPlans.h"

namespace cs764_tests {

static Plan * Query ()
{
	Plan * result = new WitnessPlan (new SortPlan (new WitnessPlan (new ScanPlan ("data/orders.tsv")), {0, 1, 2}, DISTINCT));
	return new WritePlan (result, "out/t04_sort_distinct.tsv");
}

Test const test = { "t04_sort_distinct", "in-sort duplicate removal", Query, {0, 1, 2} };

}  // namespace cs764_tests
