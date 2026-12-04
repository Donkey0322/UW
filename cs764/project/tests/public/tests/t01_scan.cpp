// t01_scan: scan a table
//
// every row of the table, unchanged
//
// columns are positions: students (0 id, 1 name, 2 year).

#include "TestPlans.h"

namespace cs764_tests {

static Plan * Query ()
{
	return new WritePlan (new WitnessPlan (new ScanPlan ("data/students.tsv")), "out/t01_scan.tsv");
}

Test const test = { "t01_scan", "scan a table", Query, {} };

}  // namespace cs764_tests
