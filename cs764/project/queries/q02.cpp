#include "QueryPlans.h"

// from students s, enrollment e
// where s.year = 'junior' and e.grade = 'D' and s.id = e.id
// Filter each side, sort the survivors on id, then INNER merge join.
void buildQuery2 (QueryRequest const & request, QueryPlan & out)
{
	std::vector <WitnessPlan *> inputs;
	std::vector <WitnessPlan *> checked;
	std::vector <int> const id = queryKey (0);
	QueryHold students (queryChecked (
			querySort (
					queryChecked (
							queryFilter (queryInput (queryScan (request.students), inputs),
									2, EQ, "junior"),
							checked),
					id, PLAIN, ALL_ROWS),
			checked));
	QueryHold enrollment (queryChecked (
			querySort (
					queryChecked (
							queryFilter (queryInput (queryScan (request.enrollment), inputs),
									2, EQ, "D"),
							checked),
					id, PLAIN, ALL_ROWS),
			checked));
	Plan * const left = students.release ();
	Plan * const right = enrollment.release ();
	QueryHold joined (queryChecked (
			queryJoin (left, right, id, id, INNER), checked));
	QueryHold root (queryWrite (joined.release (), request.output));
	out.inputs.swap (inputs);
	out.checked.swap (checked);
	out.description = "Q2 Witness(MergeJoin INNER id = id ("
			"Witness(Sort id Witness(Filter year EQ junior Witness(Scan students))), "
			"Witness(Sort id Witness(Filter grade EQ D Witness(Scan enrollment)))))";
	out.reset (root.release ());
} // buildQuery2
