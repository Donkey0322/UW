// TestPlans.h: what the tests use besides your plans.
//
// A test builds its query from your plan classes (PlanTypes.h lists the
// constructors), reading a table of data/ and writing its result to out/:
//
//     Plan * result = new WitnessPlan (new SortPlan (new WitnessPlan (new ScanPlan ("data/students.tsv")), {0}));
//     return new WritePlan (result, "out/t02_sort.tsv");
//
// The kit runs the plan, then compares out/<test>.tsv with
// expected/<test>.tsv.

#pragma once

#include <stdexcept>
#include <string>
#include <vector>

#include <PlanTypes.h>  // by the include path: your engine's copy, if it has one

namespace cs764_tests {

// thrown by a plan your engine cannot build: the test is then UNSUPPORTED
// rather than passed
struct Unsupported : std::runtime_error
{
	explicit Unsupported (std::string const & why) : std::runtime_error (why) {}
};

// ---- optional helpers: a TSV reader and writer ------------------------------------

// one value of a TSV file: NULL (\N), or text
struct Cell
{
	bool null;
	std::string text;
};
typedef std::vector<Cell> Row;
typedef std::vector<Row> Rows;

// a small TSV parser: the rows of a table (its header line skipped; 'names',
// if given, receives the column names)
Rows ReadTsv (std::string const & path, std::vector<std::string> * names = NULL);
// write rows as TSV: no header line, \N for NULL
void WriteTsv (std::string const & path, Rows const & rows);

}  // namespace cs764_tests

// your plan classes, as the adapter folder's EnginePlans.h maps them
#include <EnginePlans.h>

namespace cs764_tests {

// ---- the tests ---------------------------------------------------------------
//
// How a test is judged: its result, out/<name>.tsv, is compared with
// expected/<name>.tsv, value by value.  A value of digits only is a number
// and may be written with leading zeros or without: 0007 and 7 are the same.
//  1. Same rows, in any order: a join or a scan may output its rows in any
//     order and still be right.
//  2. If the test lists 'sortedOn' columns, the rows must also be sorted on
//     them.  A column of numbers may be in the order of strings (10 < 9) or
//     of numbers (9 < 10); other values compare as strings.  Only the keys
//     are checked: rows with equal keys may come in any order.
//  3. NULL may sort before every value or after every value, the same in
//     every column.

struct Test
{
	char const * name;         // its result is out/<name>.tsv, compared with expected/<name>.tsv
	char const * description;
	Plan * (* plan) ();        // builds the query
	std::vector<int> sortedOn;          // the result must be sorted on these columns; {} for any order
};

// each tests/<name>.cpp defines its test, e.g.
//     Test const test = { "t02_sort", "sort on one column", Query, {0} };
// and is built into its own program, whose main (RunTests.cpp) runs it
extern Test const test;
// runs the test in its own process with a time limit; prints PASS, FAIL or
// UNSP and why
int RunTest (Test const & test);

}  // namespace cs764_tests
