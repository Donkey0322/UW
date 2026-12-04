#pragma once

#include <vector>

#include "PlanTypes.h"
#include "Witness.h"

class Plan;

// Deletes its plan unless release() was called. Holds a subtree until a
// parent constructor takes it.
class QueryHold
{
public:
	explicit QueryHold (Plan * plan = NULL);
	~QueryHold ();
	Plan * release ();
private:
	Plan * _plan;
	QueryHold (QueryHold const &);
	QueryHold & operator = (QueryHold const &);
};

// Paths are caller-owned and stay valid for the whole run. Output is a TSV
// file with no header. The builders do not open it; Write does that at init.
struct QueryRequest
{
	char const * students;
	char const * enrollment;
	char const * courses;
	char const * values;
	char const * output;
};

// root owns every plan in the tree, including the witness plans below.
// checked are operator-output witnesses. inputs wrap raw scans and are not
// required to report sortVerified().
struct QueryPlan
{
	Plan * root;
	std::vector <WitnessPlan *> checked;
	std::vector <WitnessPlan *> inputs;
	char const * description;

	QueryPlan ();
	~QueryPlan ();
	void reset (Plan * plan);
private:
	QueryPlan (QueryPlan const &);
	QueryPlan & operator = (QueryPlan const &);
};

void buildQuery1 (QueryRequest const & request, QueryPlan & out);
void buildQuery2 (QueryRequest const & request, QueryPlan & out);
void buildQuery3 (QueryRequest const & request, QueryPlan & out);
void buildQuery4 (QueryRequest const & request, QueryPlan & out);
void buildQuery5 (QueryRequest const & request, QueryPlan & out);
void buildQuery6 (QueryRequest const & request, QueryPlan & out);

// Same factories the six plans use. A throwing constructor follows that
// operator's own child-cleanup contract; the factory does not free a child
// the constructor already deleted.
Plan * queryScan (char const * path);
Plan * queryWitness (Plan * input);
Plan * queryInput (Plan * input, std::vector <WitnessPlan *> & inputs);
WitnessPlan * queryChecked (Plan * input, std::vector <WitnessPlan *> & checked);
Plan * querySort (Plan * input, std::vector <int> const & keys, SortMode mode, int counted);
Plan * queryFilter (Plan * input, int column, Op op, char const * value);
Plan * queryJoin (Plan * left, Plan * right,
		std::vector <int> const & leftKeys, std::vector <int> const & rightKeys,
		JoinType type);
Plan * queryInStream (Plan * input, std::vector <int> const & keys, SortMode mode, int counted);
Plan * queryWrite (Plan * input, char const * path);
std::vector <int> queryKey (int column);
std::vector <int> queryKey (int first, int second);

// Throws PlanError when a constructor contract is broken. Allocation balance
// is checked only when queryAllocTracked() is true.
void querySelfCheck (char const * students, char const * enrollment);

// 1 when this binary counts operator new. AddressSanitizer replaces it, so
// the sanitized binary returns 0 and does not inject failures.
int queryAllocTracked ();
void queryArmAllocFail (int at);
int queryOutstanding ();
