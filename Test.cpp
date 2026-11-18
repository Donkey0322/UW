#include "Iterator.h"
#include "Scan.h"
#include "Sort.h"
#include "Write.h"

static RowCount const RECORD_COUNT = 100000;
static RowSize const RECORD_SIZE = 8;
static char const * const INPUT_PATH = NULL;  // NULL: generate random records
static char const * const OUTPUT_PATH = "output.txt";

int main (int argc, char * argv [])
{
	TRACE (false);

	Plan * const plan = new WritePlan (new SortPlan (new ScanPlan (RECORD_COUNT, RECORD_SIZE, INPUT_PATH)), OUTPUT_PATH);

	Iterator * const it = plan->init ();
	it->run ();
	delete it;
	delete plan;

	return 0;
} // main
