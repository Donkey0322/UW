#include "QueryPlans.h"

// from students s, enrollment e, courses c where c.no = e.no and s.id = e.id
// First INNER join is students.id = enrollment.id. That result is
// s.id, s.name, s.year, e.id, e.no, e.grade. It is sorted again on column 4
// (e.no) before the second INNER join with courses.no (column 0).
void buildQuery4 (QueryRequest const & request, QueryPlan & out)
{
	std::vector <WitnessPlan *> inputs;
	std::vector <WitnessPlan *> checked;
	std::vector <int> const id = queryKey (0);
	std::vector <int> const courseNo = queryKey (4);
	std::vector <int> const courseKey = queryKey (0);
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
	QueryHold byId (queryChecked (
			queryJoin (left, right, id, id, INNER), checked));
	QueryHold byCourse (queryChecked (
			querySort (byId.release (), courseNo, PLAIN, ALL_ROWS), checked));
	QueryHold courses (queryChecked (
			querySort (queryInput (queryScan (request.courses), inputs),
					courseKey, PLAIN, ALL_ROWS),
			checked));
	Plan * const courseSide = byCourse.release ();
	Plan * const coursesSide = courses.release ();
	QueryHold joined (queryChecked (
			queryJoin (courseSide, coursesSide, courseNo, courseKey, INNER), checked));
	QueryHold root (queryWrite (joined.release (), request.output));
	out.inputs.swap (inputs);
	out.checked.swap (checked);
	out.description = "Q4 Witness(MergeJoin INNER e.no = c.no ("
			"Witness(Sort column 4 Witness(MergeJoin INNER s.id = e.id ("
			"Witness(Sort id Witness(Scan students)), "
			"Witness(Sort id Witness(Scan enrollment))))), "
			"Witness(Sort no Witness(Scan courses))))";
	out.reset (root.release ());
} // buildQuery4
