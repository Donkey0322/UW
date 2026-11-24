#include "QueryPlans.h"

// count(distinct A) group by B, in two operators.
// Sort COUNT keys={1,0} countedColumn=ALL_ROWS emits B, A, and the raw
// multiplicity of that pair. Payload columns are not keys, so they collapse.
// InStream COUNT keys={0} countedColumn=1 then counts non-NULL A values in
// that output. The multiplicity column is not the counted column. NULL A is
// kept through the first operator so an all-NULL group still reaches the
// second and is emitted with count 0.
void buildQuery6 (QueryRequest const & request, QueryPlan & out)
{
	std::vector <WitnessPlan *> inputs;
	std::vector <WitnessPlan *> checked;
	std::vector <int> const pairKeys = queryKey (1, 0);
	std::vector <int> const group = queryKey (0);
	QueryHold input (queryInput (queryScan (request.values), inputs));
	QueryHold sorted (querySort (input.release (), pairKeys, COUNT, ALL_ROWS));
	QueryHold pairs (queryChecked (sorted.release (), checked));
	QueryHold counted (queryInStream (pairs.release (), group, COUNT, 1));
	QueryHold distinct (queryChecked (counted.release (), checked));
	QueryHold root (queryWrite (distinct.release (), request.output));
	out.inputs.swap (inputs);
	out.checked.swap (checked);
	out.description = "Q6 Witness(InStream COUNT keys={0} countedColumn=1 "
			"Witness(Sort COUNT keys={1,0} countedColumn=ALL_ROWS Witness(Scan values)))";
	out.reset (root.release ());
} // buildQuery6
