#include "QueryPlans.h"

// from students s left join enrollment e on s.id = e.id
// Sort both sides on id, then LEFT_OUTER merge join. Unmatched students
// keep NULL in every enrollment column.
void buildQuery3 (QueryRequest const & request, QueryPlan & out)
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
			queryJoin (left, right, id, id, LEFT_OUTER), checked));
	QueryHold root (queryWrite (joined.release (), request.output));
	out.inputs.swap (inputs);
	out.checked.swap (checked);
	out.description = "Q3 Witness(MergeJoin LEFT_OUTER id = id ("
			"Witness(Sort id Witness(Scan students)), "
			"Witness(Sort id Witness(Scan enrollment))))";
	out.reset (root.release ());
} // buildQuery3
