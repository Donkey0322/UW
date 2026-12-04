// t05_instream_distinct: in-stream duplicate removal
//
// select distinct * from orders, on input already sorted
//
// columns are positions: orders (0 cust, 1 item, 2 qty).

#include "TestPlans.h"

namespace cs764_tests {

static Plan * Query ()
{
	Plan * sorted = new WitnessPlan (new SortPlan (new WitnessPlan (new ScanPlan ("data/orders.tsv")), {0, 1, 2}));
	Plan * result = new WitnessPlan (new InStreamPlan (sorted, {0, 1, 2}, DISTINCT));
	return new WritePlan (result, "out/t05_instream_distinct.tsv");
}

Test const test = { "t05_instream_distinct", "in-stream duplicate removal", Query, {0, 1, 2} };

}  // namespace cs764_tests
