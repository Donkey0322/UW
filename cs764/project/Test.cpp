#include <new>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <limits.h>
#include <sys/stat.h>
#include <vector>

#include "Scan.h"
#include "Sort.h"
#include "StorageTierOptions.h"
#include "Witness.h"
#include "Write.h"

// Test harness only. Not part of the official CLI. A positive value makes the
// next matching adopt*() object allocation throw std::bad_alloc once.
extern "C" int cs764_cli_fail_write_new = 0;
extern "C" int cs764_cli_fail_witness_new = 0;

namespace
{

// Deletes its plan unless release() was called. Holds a finished child until
// the outer plan object has been allocated and constructed.
class PlanOwner
{
public:
	explicit PlanOwner (Plan * const plan = NULL) : _plan (plan) {}
	~PlanOwner () { delete _plan; }
	Plan * get () const { return _plan; }
	Plan * release ()
	{
		Plan * const plan = _plan;
		_plan = NULL;
		return plan;
	}
private:
	Plan * _plan;
	PlanOwner (PlanOwner const &);
	PlanOwner & operator = (PlanOwner const &);
};

// WritePlan does not delete its child when its constructor throws. Keep the
// child until allocation and construction both succeed.
WritePlan * adoptWrite (PlanOwner & child, char const * const path)
{
	void * memory = NULL;
	try
	{
		if (cs764_cli_fail_write_new > 0)
		{
			cs764_cli_fail_write_new = 0;
			throw std::bad_alloc ();
		}
		memory = ::operator new (sizeof (WritePlan));
	}
	catch (...)
	{
		throw;
	}
	try
	{
		new (memory) WritePlan (child.get (), path);
	}
	catch (...)
	{
		::operator delete (memory);
		throw;
	}
	child.release ();
	return static_cast <WritePlan *> (memory);
} // adoptWrite

// WitnessPlan does not delete its child when its constructor throws.
WitnessPlan * adoptWitness (PlanOwner & child)
{
	void * memory = NULL;
	try
	{
		if (cs764_cli_fail_witness_new > 0)
		{
			-- cs764_cli_fail_witness_new;
			if (cs764_cli_fail_witness_new == 0)
				throw std::bad_alloc ();
		}
		memory = ::operator new (sizeof (WitnessPlan));
	}
	catch (...)
	{
		throw;
	}
	try
	{
		new (memory) WitnessPlan (child.get ());
	}
	catch (...)
	{
		::operator delete (memory);
		throw;
	}
	child.release ();
	return static_cast <WitnessPlan *> (memory);
} // adoptWitness

// Legacy SortPlan does not delete its child when its constructor throws.
SortPlan * adoptSortLegacy (PlanOwner & child)
{
	void * memory = NULL;
	try
	{
		memory = ::operator new (sizeof (SortPlan));
	}
	catch (...)
	{
		throw;
	}
	try
	{
		new (memory) SortPlan (child.get ());
	}
	catch (...)
	{
		::operator delete (memory);
		throw;
	}
	child.release ();
	return static_cast <SortPlan *> (memory);
} // adoptSortLegacy

// Keyed SortPlan deletes its child from the function-try if construction
// throws. Release only after the SortPlan block has been allocated.
SortPlan * adoptSortKeys (PlanOwner & child, std::vector<int> const & keys)
{
	void * memory = NULL;
	try
	{
		memory = ::operator new (sizeof (SortPlan));
	}
	catch (...)
	{
		throw;
	}
	Plan * const input = child.release ();
	try
	{
		new (memory) SortPlan (input, keys);
	}
	catch (...)
	{
		::operator delete (memory);
		throw;
	}
	return static_cast <SortPlan *> (memory);
} // adoptSortKeys

} // namespace

static RowCount const DEFAULT_COUNT = 100000;
static RowSize const DEFAULT_SIZE = 8;
static unsigned int const DEFAULT_SEED = 1;
static char const * const DEFAULT_OUTPUT = "output.txt";

static void usage (FILE * const out)
{
	fprintf (out,
			"Usage: Test.exe [options]\n"
			"\n"
			"In-memory sort of fixed-length records, or of a multi-column TSV table.\n"
			"\n"
			"Options:\n"
			"  --count N     Fixed-length: records to generate, or, with --input,\n"
			"                the maximum number to read. 0 is legal. Not used with --tsv.\n"
			"  --size N      Fixed-length bytes per record. Must be an integer >= 1.\n"
			"                Not used with --tsv.\n"
			"  --input PATH  Fixed-length file, or, with --tsv, a TSV table.\n"
			"  --output PATH Write sorted records to PATH (default: output.txt).\n"
			"  --seed N      Seed for generated fixed-length records (default: 1).\n"
			"  --tsv         Read --input as TSV (header, tabs, \\N for NULL) and\n"
			"                write TSV without a header. This is not the fixed-length reader.\n"
			"  --keys LIST   Comma-separated 0-based columns, most significant first.\n"
			"                Required with --tsv. Example: --keys 2,1\n"
			"  --adaptive on|off\n"
			"                Per-sort batch adaptive merge. Default: on.\n"
			"                off uses the original bottom-up merge sort.\n"
			"  --ovc on|off  Final-merge offset-value coding; default off.\n"
            "  --read-ahead on|off\n"
            "                One final disk run; default off.\n"
			"  --cache-runs on|off\n"
			"                Per-sort cache-sized in-memory subruns. Default: on.\n"
			"                Same merge tree; only independent merge order changes.\n"
			"  --storage-tiers on|off  Default off; requires both existing roots.\n"
            "  --ssd-dir PATH --hdd-dir PATH --ssd-limit BYTES --hdd-limit BYTES\n"
			"  --help        Show this help and exit successfully.\n"
			"\n"
			"File mode (--count): --count is a cap, not a required length. Reading\n"
			"stops after --count records or at end of file, whichever comes first.\n"
			"A file shorter than --count is not an error; the records that were\n"
			"read are sorted. Records beyond the cap are not read. --count 0 reads\n"
			"nothing, even if the file is non-empty.\n"
			"\n"
			"Each record is --size bytes. Newline and carriage return are\n"
			"separators and are not part of the record. A trailing partial record\n"
			"(fewer than --size bytes before end of file) is not emitted.\n"
			"\n"
			"The same --seed and generation parameters reproduce the same records.\n"
			"Diagnostics go to stderr. The output file contains only records.\n"
			"\n"
			"MEMORY_SIZE in MemHierarchy.h is the accounted working memory of one\n"
			"sort, not the whole process. A record that does not fit fails.\n"
			"Larger input is sorted through temporary runs on disk.\n");
} // usage

static int fail (char const * const message)
{
	fprintf (stderr, "error: %s\n", message);
	fflush (stderr);
	return 1;
} // fail

static bool parseU64 (char const * const text, uint64_t & value)
{
	if (text == NULL  ||  text [0] == '\0')
		return false;

	uint64_t const maximum = ~(uint64_t) 0;
	uint64_t v = 0;
	for (size_t i = 0;  text [i] != '\0';  ++ i)
	{
		if (text [i] < '0'  ||  text [i] > '9')
			return false;
		uint64_t const digit = (uint64_t) (text [i] - '0');
		if (v > (maximum - digit) / 10)
			return false;
		v = v * 10 + digit;
	}
	value = v;
	return true;
} // parseU64

// 1: matched and value is set. 0: not this option. -1: this option, no value.
static int takeOption (char const * const arg, char const * const name,
		int const argc, char * argv [], int & index, char const * & value)
{
	size_t const n = strlen (name);
	if (strncmp (arg, name, n) != 0)
		return 0;
	if (arg [n] == '=')
	{
		value = arg + n + 1;
		return 1;
	}
	if (arg [n] != '\0')
		return 0;
	if (index + 1 >= argc)
		return -1;
	value = argv [++ index];
	return 1;
} // takeOption

static bool readableFile (char const * const path)
{
	struct stat st;
	if (stat (path, & st) != 0)
		return false;
	// fopen succeeds for a directory and the first read then looks like EOF.
	if ( ! S_ISREG (st.st_mode))
		return false;
	FILE * const file = fopen (path, "r");
	if (file == NULL)
		return false;
	fclose (file);
	return true;
} // readableFile

// Fail closed paths without truncating an existing output file. A new path
// is created only long enough to see that it can be opened, then removed.
static bool outputPathUsable (char const * const path)
{
	FILE * const existing = fopen (path, "r");
	bool const existed = (existing != NULL);
	if (existing != NULL)
		fclose (existing);

	FILE * const file = fopen (path, "a");
	if (file == NULL)
		return false;
	fclose (file);
	if ( ! existed)
		remove (path);
	return true;
} // outputPathUsable

#ifdef CS764_CLI_MAIN
int CS764_CLI_MAIN (int argc, char * argv [])
#else
int main (int argc, char * argv [])
#endif
{
	TRACE (false);

	for (int i = 1;  i < argc;  ++ i)
	{
		if (strcmp (argv [i], "--help") == 0)
		{
			usage (stdout);
			return 0;
		}
	}

	uint64_t countValue = DEFAULT_COUNT;
	uint64_t sizeValue = DEFAULT_SIZE;
	uint64_t seedValue = DEFAULT_SEED;
	char const * inputPath = NULL;
	char const * outputPath = DEFAULT_OUTPUT;
	char const * keysText = NULL;
	bool tsv = false;
	bool countSet = false;
	bool sizeSet = false;
	bool adaptive = true;
	bool cacheRuns = true;
    bool readAhead = false;
    bool ovc=false, seenOvc=false;
    StorageTierOptions tiers;
    bool seenAdaptive = false, seenCache = false, seenReadAhead = false;

	for (int i = 1;  i < argc;  ++ i)
	{
		char const * arg = argv [i];
		char const * value = NULL;
		int taken = 0;

		taken = takeOption (arg, "--count", argc, argv, i, value);
		if (taken != 0)
		{
			if (taken < 0)
				return fail ("--count requires a value");
			if ( ! parseU64 (value, countValue))
				return fail ("--count must be a non-negative integer");
			countSet = true;
			continue;
		}

		taken = takeOption (arg, "--size", argc, argv, i, value);
		if (taken != 0)
		{
			if (taken < 0)
				return fail ("--size requires a value");
			if ( ! parseU64 (value, sizeValue))
				return fail ("--size must be a non-negative integer");
			sizeSet = true;
			continue;
		}

		taken = takeOption (arg, "--seed", argc, argv, i, value);
		if (taken != 0)
		{
			if (taken < 0)
				return fail ("--seed requires a value");
			if ( ! parseU64 (value, seedValue))
				return fail ("--seed must be a non-negative integer");
			continue;
		}

		taken = takeOption (arg, "--input", argc, argv, i, value);
		if (taken != 0)
		{
			if (taken < 0)
				return fail ("--input requires a value");
			if (value [0] == '\0')
				return fail ("--input path is empty");
			inputPath = value;
			continue;
		}

		taken = takeOption (arg, "--output", argc, argv, i, value);
		if (taken != 0)
		{
			if (taken < 0)
				return fail ("--output requires a value");
			if (value [0] == '\0')
				return fail ("--output path is empty");
			outputPath = value;
			continue;
		}

		taken = takeOption (arg, "--keys", argc, argv, i, value);
		if (taken != 0)
		{
			if (taken < 0)
				return fail ("--keys requires a value");
			if (value [0] == '\0')
				return fail ("--keys is empty");
			keysText = value;
			continue;
		}

		if (strcmp (arg, "--tsv") == 0)
		{
			tsv = true;
			continue;
		}

		taken = takeOption (arg, "--adaptive", argc, argv, i, value);
		if (taken != 0)
		{
			if (seenAdaptive) return fail ("duplicate --adaptive");
            seenAdaptive = true;
            if (taken < 0)
				return fail ("--adaptive requires on or off");
			if (strcmp (value, "on") == 0)
				adaptive = true;
			else if (strcmp (value, "off") == 0)
				adaptive = false;
			else
				return fail ("--adaptive must be on or off");
			continue;
		}

		taken = takeOption (arg, "--cache-runs", argc, argv, i, value);
		if (taken != 0)
		{
			if (seenCache) return fail ("duplicate --cache-runs");
            seenCache = true;
            if (taken < 0)
				return fail ("--cache-runs requires on or off");
			if (strcmp (value, "on") == 0)
				cacheRuns = true;
			else if (strcmp (value, "off") == 0)
				cacheRuns = false;
			else
				return fail ("--cache-runs must be on or off");
			continue;
		}

        taken = takeOption (arg, "--read-ahead", argc, argv, i, value);
        if (taken != 0)
        {
            if (seenReadAhead) return fail ("duplicate --read-ahead");
            seenReadAhead = true;
            if (taken < 0) return fail ("--read-ahead requires on or off");
            if (strcmp (value, "on") == 0) readAhead = true;
            else if (strcmp (value, "off") == 0) readAhead = false;
            else return fail ("--read-ahead must be on or off");
            continue;
        }

        taken = takeOption(arg,"--ovc",argc,argv,i,value);
        if (taken!=0)
        {
            if (seenOvc) return fail("duplicate --ovc");
            seenOvc=true;
            if (taken<0) return fail("--ovc requires on or off");
            if (strcmp(value,"on")==0) ovc=true;
            else if (strcmp(value,"off")==0) ovc=false;
            else return fail("--ovc must be on or off");
            continue;
        }

        {
            char const *names[]={"--storage-tiers","--ssd-dir","--hdd-dir","--ssd-limit","--hdd-limit"};
            bool matched=false;
            for(int k=0;k<5;++k) {
                taken=takeOption(arg,names[k],argc,argv,i,value);
                if(!taken) continue;
                if(taken<0 || !tiers.set(k,value)) return fail("invalid or duplicate storage tier option");
                matched=true; break;
            }
            if(matched) continue;
        }

		if (arg [0] == '-')
		{
			fprintf (stderr, "error: unknown option %s\n", arg);
			fflush (stderr);
			return 1;
		}

		fprintf (stderr, "error: unexpected argument %s\n", arg);
		fflush (stderr);
		return 1;
	}

	std::vector<int> keys;
	if (tsv)
	{
		if (inputPath == NULL)
			return fail ("--tsv requires --input");
		if (keysText == NULL)
			return fail ("--tsv requires --keys");
		if (countSet || sizeSet)
			return fail ("--tsv does not use --count or --size");
		size_t start = 0;
		for (size_t i = 0;  ;  ++ i)
		{
			bool const end = keysText [i] == '\0';
			if ( ! end  &&  keysText [i] != ',')
				continue;
			if (i == start)
				return fail ("--keys has an empty column");
			uint64_t column = 0;
			char saved [64];
			size_t const length = i - start;
			if (length >= sizeof saved)
				return fail ("--keys column is too long");
			memcpy (saved, keysText + start, length);
			saved [length] = '\0';
			if ( ! parseU64 (saved, column)  ||  column > 1000000)
				return fail ("--keys columns must be non-negative integers");
			keys.push_back ((int) column);
			if (end)
				break;
			start = i + 1;
		}
	}
	else if (keysText != NULL)
		return fail ("--keys is only valid with --tsv");

	if ( ! tsv  &&  (sizeValue == 0  ||  sizeValue > (uint64_t) UINT32_MAX))
	{
		fprintf (stderr,
				"error: --size must be an integer from 1 to %lu\n",
				(unsigned long) UINT32_MAX);
		fflush (stderr);
		return 1;
	}
	if (seedValue > (uint64_t) UINT_MAX)
	{
		fprintf (stderr,
				"error: --seed must fit in unsigned int (0 to %lu)\n",
				(unsigned long) UINT_MAX);
		fflush (stderr);
		return 1;
	}

	if (inputPath != NULL  &&  ! readableFile (inputPath))
	{
		fprintf (stderr, "error: cannot open input file %s\n", inputPath);
		fflush (stderr);
		return 1;
	}
	if ( ! outputPathUsable (outputPath))
	{
		fprintf (stderr, "error: cannot open output file %s\n", outputPath);
		fflush (stderr);
		return 1;
	}

	// srand/rand is the generator behind Record::fillRandom. Seeding here,
	// before Scan runs, makes the same parameters reproduce the same file.
	srand ((unsigned int) seedValue);

	Plan * plan = NULL;
	Iterator * it = NULL;
	try
	{
		if (tsv)
		{
			PlanOwner scan (new ScanPlan (inputPath));
			PlanOwner inner (adoptWitness (scan));
			PlanOwner sorting (adoptSortKeys (inner, keys));
			SortPlan * const sortPlan = static_cast <SortPlan *> (sorting.get ());
			sortPlan->setAdaptiveEnabled (adaptive);
			sortPlan->setCacheRunsEnabled (cacheRuns);
            sortPlan->setReadAheadEnabled (readAhead);
            sortPlan->setOffsetValueCodingEnabled(ovc);
            tiers.apply(sortPlan);
			PlanOwner witnessed (adoptWitness (sorting));
			plan = adoptWrite (witnessed, outputPath);
		}
		else
		{
			PlanOwner scan (new ScanPlan ((RowCount) countValue,
					(RowSize) sizeValue, inputPath));
			PlanOwner sorting (adoptSortLegacy (scan));
			SortPlan * const sortPlan = static_cast <SortPlan *> (sorting.get ());
			sortPlan->setAdaptiveEnabled (adaptive);
			sortPlan->setCacheRunsEnabled (cacheRuns);
            sortPlan->setReadAheadEnabled (readAhead);
            sortPlan->setOffsetValueCodingEnabled(ovc);
            tiers.apply(sortPlan);
			plan = adoptWrite (sorting, outputPath);
		}
		it = plan->init ();
		it->run ();  // commit () confirms the output buffer reached the file
		delete it;
		it = NULL;
		delete plan;
		plan = NULL;
		return 0;
	}
	catch (PlanError const & error)
	{
		delete it;
		delete plan;
		fprintf (stderr, "error: %s\n", error.message ());
		fflush (stderr);
		return 1;
	}
	catch (...)
	{
		delete it;
		delete plan;
		fprintf (stderr, "error: unexpected failure\n");
		fflush (stderr);
		return 1;
	}
#ifdef CS764_CLI_MAIN
} // CS764_CLI_MAIN
#else
} // main
#endif
