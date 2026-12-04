#include "QueryPlans.h"

// from students s, enrollment e where s.id = e.id
// Both sides are sorted on id, then INNER merge join. Bag semantics.
void buildQuery1 (QueryRequest const & request, QueryPlan & out)
{
	std::vector <WitnessPlan *> inputs;
	std::vector <WitnessPlan *> checked;
	std::vector <int> const id = queryKey (0);
	QueryHold students (queryChecked (
			querySort (queryInput (queryScan (request.students), inputs),
					id, PLAIN, ALL_ROWS),
			checked));
	QueryHold enrollment (queryChecked (
			querySort (queryInput (queryScan (request.enrollment), inputs),
					id, PLAIN, ALL_ROWS),
			checked));
	Plan * const left = students.release ();
	Plan * const right = enrollment.release ();
	QueryHold joined (queryChecked (
			queryJoin (left, right, id, id, INNER), checked));
	QueryHold root (queryWrite (joined.release (), request.output));
	out.inputs.swap (inputs);
	out.checked.swap (checked);
	out.description = "Q1 Witness(MergeJoin INNER id = id ("
			"Witness(Sort id Witness(Scan students)), "
			"Witness(Sort id Witness(Scan enrollment))))";
	out.reset (root.release ());
} // buildQuery1
