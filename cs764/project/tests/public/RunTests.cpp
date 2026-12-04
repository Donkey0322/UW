// The program of one test: tests/<name>.cpp defines 'test', and this runs
// it and prints its result line.  The Makefile builds one such program per
// file in tests/ and runs them all.

#include "TestPlans.h"

int main ()
{
	return cs764_tests::RunTest (cs764_tests::test) > 0 ? 1 : 0;
}
