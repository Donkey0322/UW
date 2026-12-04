// The test kit: tables, results, checks, and the test runner.  It knows a
// student's engine only as Plan, Iterator and Record, and its files as TSV.

#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <fstream>
#include <iterator>
#include <sstream>

#include "TestPlans.h"

namespace cs764_tests {

static void Fail (std::string const & what)
{
	throw std::runtime_error (what);
} // Fail

// ---- text ---------------------------------------------------------------------

static std::vector<std::string> Split (std::string const & line, char separator)
{
	std::vector<std::string> fields;
	std::string field;
	for (size_t i = 0;  i <= line.size ();  ++ i)
		if (i == line.size () || line [i] == separator)
		{
			fields.push_back (field);
			field.clear ();
		}
		else
			field += line [i];
	return fields;
} // Split

static std::string LineOf (Row const & row)
{
	std::string line;
	for (size_t i = 0;  i < row.size ();  ++ i)
		line += (i > 0 ? "\t" : "") + (row [i].null ? std::string ("\\N") : row [i].text);
	return line;
} // LineOf

static Row ParseLine (std::string const & line)
{
	std::vector<std::string> const fields = Split (line, '\t');
	Row row;
	for (size_t i = 0;  i < fields.size ();  ++ i)
	{
		Cell c;
		c.null = fields [i] == "\\N";
		c.text = c.null ? "" : fields [i];
		row.push_back (c);
	}
	return row;
} // ParseLine

// ---- directories ------------------------------------------------------------

// out/: the results the tests' WritePlans write, and the engine's logs
static std::string Dir (char const * name)
{
	mkdir (name, 0755);
	return std::string (name) + "/";
} // Dir

static std::string OutDir () { return Dir ("out"); }

// ---- results ---------------------------------------------------------------------

// a result file: no header line, tab-separated, \\N = NULL
static Rows ReadResult (std::string const & path)
{
	std::ifstream in (path.c_str ());
	if ( ! in)  Fail ("no result file " + path + " (your WritePlan writes the TSV there)");
	Rows rows;
	for (std::string line;  std::getline (in, line);  )
	{
		if ( ! line.empty () && line [line.size () - 1] == '\r')  line.erase (line.size () - 1);  // "\r\n" lines
		if ( ! line.empty ())
			rows.push_back (ParseLine (line));
	}
	return rows;
} // ReadResult

// ---- judging ------------------------------------------------------------------

static bool IsNumber (std::string const & text)
{
	return ! text.empty () && text.find_first_not_of ("0123456789") == std::string::npos;
} // IsNumber

// the first row out of order on 'keys' ("" if none): values compared as
// strings or, with 'numbers', a column of numbers as numbers; NULL before
// every value or, with 'nullLast', after every value
static std::string RowsOutOfOrder (Rows const & rows, std::vector<int> const & keys, bool numbers, bool nullLast)
{
	// the key columns that hold only numbers
	std::vector<bool> numeric (keys.size (), numbers);
	for (size_t r = 0;  r < rows.size ();  ++ r)
		for (size_t k = 0;  k < keys.size ();  ++ k)
		{
			if (keys [k] < 0 || (size_t) keys [k] >= rows [r].size ())  Fail ("a key column the result does not have");
			Cell const & cell = rows [r] [keys [k]];
			if ( ! cell.null && ! IsNumber (cell.text))  numeric [k] = false;
		}
	std::vector<std::pair<int, std::string> > previous;
	for (size_t r = 0;  r < rows.size ();  ++ r)
	{
		std::vector<std::pair<int, std::string> > tuple;
		for (size_t k = 0;  k < keys.size ();  ++ k)
		{
			Cell const & cell = rows [r] [keys [k]];
			std::string text = cell.text;
			if (numeric [k] && text.size () < 40)
				text.insert (0, 40 - text.size (), '0');  // as a number
			tuple.push_back (std::make_pair (cell.null ? (nullLast ? 1 : -1) : 0, text));
		}
		if (r > 0 && tuple < previous)
			return "row out of order: " + LineOf (rows [r]) + "  (after " + LineOf (rows [r - 1]) + ")";
		previous = tuple;
	}
	return "";
} // RowsOutOfOrder

// whichever the engine does: numbers as strings or as numbers, NULL first or
// NULL last
static std::string RowsOutOfOrder (Rows const & rows, std::vector<int> const & keys)
{
	std::string const first = RowsOutOfOrder (rows, keys, false, false);
	if (first.empty () || RowsOutOfOrder (rows, keys, false, true).empty ()
			|| RowsOutOfOrder (rows, keys, true, false).empty () || RowsOutOfOrder (rows, keys, true, true).empty ())
		return "";
	return first;
} // RowsOutOfOrder

// a row as one line, for comparing rows; a number is written without leading
// zeros, so that 0007 and 7 are the same value
static std::string Comparable (Row const & row)
{
	Row plain = row;
	for (size_t i = 0;  i < plain.size ();  ++ i)
		if ( ! plain [i].null && IsNumber (plain [i].text))
		{
			size_t const digit = plain [i].text.find_first_not_of ('0');
			plain [i].text = digit == std::string::npos ? "0" : plain [i].text.substr (digit);
		}
	return LineOf (plain);
} // Comparable

// the rows missing from 'got' and the rows it has too many ("" if none),
// whatever their order
static std::string MissingOrExtraRows (Rows const & got, Rows const & expected)
{
	std::vector<std::string> g, e;
	for (size_t i = 0;  i < got.size ();  ++ i)  g.push_back (Comparable (got [i]));
	for (size_t i = 0;  i < expected.size ();  ++ i)  e.push_back (Comparable (expected [i]));
	std::sort (g.begin (), g.end ());
	std::sort (e.begin (), e.end ());
	if (g == e)  return "";
	std::vector<std::string> missing, extra;
	std::set_difference (e.begin (), e.end (), g.begin (), g.end (), std::back_inserter (missing));
	std::set_difference (g.begin (), g.end (), e.begin (), e.end (), std::back_inserter (extra));
	std::ostringstream out;
	out << "got " << g.size () << " rows, expected " << e.size () << "; ";
	out << missing.size () << " missing";
	for (size_t i = 0;  i < missing.size () && i < 3;  ++ i)  out << " [" << missing [i] << "]";
	out << ", " << extra.size () << " unexpected";
	for (size_t i = 0;  i < extra.size () && i < 3;  ++ i)  out << " [" << extra [i] << "]";
	return out.str ();
} // MissingOrExtraRows

static std::string Judge (Test const & test)
{
	Rows got = ReadResult (OutDir () + test.name + ".tsv"), expected;
	{
		// an expected file has the format of a result
		std::string const path = std::string ("expected/") + test.name;
		if ( ! std::ifstream ((path + ".tsv").c_str ()))  Fail ("cannot read " + path + ".tsv");
		expected = ReadResult (path + ".tsv");
	}
	std::string problem = MissingOrExtraRows (got, expected);       // rule 1
	if (problem.empty () && ! test.sortedOn.empty ())
		problem = RowsOutOfOrder (got, test.sortedOn);  // rules 2 and 3
	return problem;
} // Judge

// ---- helpers ------------------------------------------------------------------

Rows ReadTsv (std::string const & path, std::vector<std::string> * names)
{
	std::ifstream in (path.c_str ());
	if ( ! in)  Fail ("cannot read " + path);
	std::string line;
	if ( ! std::getline (in, line))  Fail (path + ": no header line");
	std::vector<std::string> const columns = Split (line, '\t');
	if (names != NULL)  * names = columns;
	Rows rows;
	while (std::getline (in, line))
	{
		if (line.empty ())  continue;
		Row const row = ParseLine (line);
		if (row.size () != columns.size ())  Fail (path + ": a line with the wrong number of values: " + line);
		rows.push_back (row);
	}
	return rows;
} // ReadTsv

void WriteTsv (std::string const & path, Rows const & rows)
{
	std::ofstream out (path.c_str ());
	for (size_t i = 0;  i < rows.size ();  ++ i)
		out << LineOf (rows [i]) << '\n';
	if ( ! out)  Fail ("cannot write " + path);
} // WriteTsv

// ---- runner ---------------------------------------------------------------------

// in the child process: build the plan, run it, delete it
static int RunChild (Test const & test)
{
	try
	{
		Plan * const plan = test.plan ();
		Iterator * const it = plan->init ();
		for (Record * row;  (row = it->next ()) != NULL;  )
			delete row;
		delete it;
		delete plan;
	}
	catch (Unsupported const & e)
	{
		fprintf (stderr, "\nUNSUPPORTED: %s\n", e.what ());
		return 4;
	}
	catch (std::exception const & e)
	{
		fprintf (stderr, "\nEXCEPTION: %s\n", e.what ());
		return 3;
	}
	return 0;
} // RunChild

static std::string LastLineStarting (std::string const & path, std::string const & prefix)
{
	std::ifstream in (path.c_str ());
	std::string line, found;
	while (std::getline (in, line))
		if (line.compare (0, prefix.size (), prefix) == 0)
			found = line.substr (prefix.size ());
	return found;
} // LastLineStarting

// 'quiet': only each test's own line, no header and no total
static int Run (Test const * tests, size_t count, int argc, char * argv [], bool quiet)
{
	unsigned const seconds = getenv ("TEST_TIMEOUT") ? (unsigned) atoi (getenv ("TEST_TIMEOUT")) : 120;
	std::string const out = OutDir ();

	int failures = 0, unsupported = 0, ran = 0, named = 0;
	for (size_t t = 0;  t < count;  ++ t)
	{
		Test const & test = tests [t];
		bool selected = argc <= 1;
		for (int a = 1;  a < argc;  ++ a)
			selected = selected || strncmp (argv [a], test.name, strlen (argv [a])) == 0;
		if ( ! selected)  continue;
		++ named;
		++ ran;

		std::string const log = out + test.name + ".log";
		// never judge an earlier run's result
		remove ((out + test.name + ".tsv").c_str ());
		fflush (stdout);
		pid_t const pid = fork ();
		if (pid == 0)
		{
			// the engine prints freely: keep that in the log
			FILE * const f = freopen (log.c_str (), "w", stdout);
			(void) f;
			dup2 (fileno (stdout), 2);
			alarm (seconds);
			int const status = RunChild (test);
			fflush (stdout);
			fflush (stderr);
			_exit (status);
		}
		int status = 0;
		waitpid (pid, & status, 0);

		std::string problem, verdict = "PASS";
		if (WIFSIGNALED (status))
			problem = WTERMSIG (status) == SIGALRM ? "time limit exceeded"
				: std::string ("crashed: ") + strsignal (WTERMSIG (status));
		else if (WEXITSTATUS (status) == 4)
		{
			verdict = "UNSUPPORTED";
			problem = LastLineStarting (log, "UNSUPPORTED: ");
		}
		else if (WEXITSTATUS (status) == 3)
			problem = "exception: " + LastLineStarting (log, "EXCEPTION: ");
		else if (WEXITSTATUS (status) != 0)
		{
			std::ostringstream text;
			text << "stopped with exit status " << WEXITSTATUS (status);
			problem = text.str ();
		}
		else
		{
			try { problem = Judge (test); }
			catch (std::exception const & e) { problem = e.what (); }
		}
		if ( ! problem.empty () && verdict == "PASS")  verdict = "FAIL";

		printf ("%-4s %-34s %s\n", verdict == "UNSUPPORTED" ? "UNSP" : verdict.c_str (),
				test.name, test.description);
		if (verdict == "UNSUPPORTED")
		{
			++ unsupported;
			printf ("      unsupported by this engine: %s\n", problem.c_str ());
		}
		else if (verdict == "FAIL")
		{
			++ failures;
			printf ("      %s (see %s)\n", problem.c_str (), log.c_str ());
		}
		fflush (stdout);
	}
	if (named == 0)
	{
		printf ("no test matches the names given\n");
		return 1;
	}
	if (quiet)  return failures + unsupported;
	printf ("%d of %d tests passed", ran - failures - unsupported, ran);
	if (unsupported > 0)  printf (", %d unsupported", unsupported);
	printf ("\n");
	return failures + unsupported;
} // Run

int RunTest (Test const & test)
{
	char * none [] = { NULL };
	return Run (& test, 1, 0, none, true);
} // RunTest

}  // namespace cs764_tests
