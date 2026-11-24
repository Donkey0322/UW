#include "QueryPlans.h"

// count(A) group by B. Sort COUNT on input column 1, counting column 0.
// Output is B, then the decimal count. NULL A is not counted. A group whose
// A values are all NULL is still emitted with count 0.
void buildQuery5 (QueryRequest const & request, QueryPlan & out)
{
	std::vector <WitnessPlan *> inputs;
	std::vector <WitnessPlan *> checked;
	std::vector <int> const group = queryKey (1);
	QueryHold input (queryInput (queryScan (request.values), inputs));
	QueryHold sorted (querySort (input.release (), group, COUNT, 0));
	QueryHold grouped (queryChecked (sorted.release (), checked));
	QueryHold root (queryWrite (grouped.release (), request.output));
	out.inputs.swap (inputs);
	out.checked.swap (checked);
	out.description = "Q5 Witness(Sort COUNT keys={1} countedColumn=0 Witness(Scan values))";
	out.reset (root.release ());
} // buildQuery5
