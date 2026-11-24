// t06_sort_count: in-sort grouping: count (*)
//
// select cust, count (*) from orders group by cust, inside the sort
//
// columns are positions: orders (0 cust, 1 item, 2 qty).

#include "TestPlans.h"

namespace cs764_tests {

static Plan * Query ()
{
	Plan * result = new WitnessPlan (new SortPlan (new WitnessPlan (new ScanPlan ("data/orders.tsv")), {0}, COUNT, ALL_ROWS));
	return new WritePlan (result, "out/t06_sort_count.tsv");
}

Test const test = { "t06_sort_count", "in-sort grouping: count (*)", Query, {0} };

}  // namespace cs764_tests
