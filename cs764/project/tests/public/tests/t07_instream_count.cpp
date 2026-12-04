// t07_instream_count: in-stream grouping: count (*)
//
// select cust, count (*) from orders group by cust, on input already sorted
//
// columns are positions: orders (0 cust, 1 item, 2 qty).

#include "TestPlans.h"

namespace cs764_tests {

static Plan * Query ()
{
	Plan * sorted = new WitnessPlan (new SortPlan (new WitnessPlan (new ScanPlan ("data/orders.tsv")), {0}));
	Plan * result = new WitnessPlan (new InStreamPlan (sorted, {0}, COUNT, ALL_ROWS));
	return new WritePlan (result, "out/t07_instream_count.tsv");
}

Test const test = { "t07_instream_count", "in-stream grouping: count (*)", Query, {0} };

}  // namespace cs764_tests
