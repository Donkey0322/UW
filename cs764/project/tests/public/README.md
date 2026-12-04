# CS764 public tests

Nineteen small tests, each checking one feature: scan, sort, duplicate removal, grouping, the merge join variants, the set operations and filter. They test the **most basic behavior**: each test is built only from your basic plans (Scan, Sort, InStream, MergeJoin, Filter, Witness, Write), each with a few parameters, on small tables. The optional HashJoinPlan is extra credit and not tested here; its constructor is listed below so that an engine that has it can be tested the same way.

- In-sort duplicate removal and grouping are parameters of **SortPlan**.
- In-stream ones are **InStreamPlan**.
- Joins and set operations are **MergeJoinPlan**.
- Selections are **FilterPlan**.

## If you have not submitted yet

Make your engine run these tests, in one of two ways:

- write your plan classes to follow the interface below directly (the constructors in "What the tests expect of your engine"); or
- keep your own classes and write an adapter that fits them to the interface (see "The adapter"). **If you write an adapter, submit it with your code.**

## If you already submitted

Add a README to your submission that maps your implementation to these basic plans: for each plan and parameter below, which class, constructor and arguments of yours does it. Describe there anything your code does beyond them.

## If your engine does more than these tests

The interface below is the **minimum your engine must handle**: every constructor, with these arguments, must work as described. You may do more on top of it. You can add parameters to these plans for more complicated tasks, as long as each added parameter has a default value, so that the calls the tests make still compile and mean the same.

These tests check only the most basic version. If your engine does more, for example other operators or parameters (two distinct counts at once, offset-value coding, read-ahead, ...), other record formats, a stronger witness, or other extra-credit features, describe it in the README of your submission: what it does, how to run it, and how you tested it. Where the interface below already has a place for it (`HashJoinPlan`, `COUNT_DISTINCT`), map it in the adapter as well.

## Files

| File | What it is |
|---|---|
| `tests/` | the 19 tests, one file each: each builds a plan from your classes |
| `adapter/EnginePlans.h` | maps the plans the tests construct onto your classes |
| `PlanTypes.h` | the constructors the tests call, and their argument types |
| `TestPlans.h`, `TestPlans.cpp`, `RunTests.cpp` | the kit: runs the tests, compares the results |
| `Makefile` | builds each test into its own program and runs them |
| `data/` | the tables your ScanPlan reads |
| `expected/` | the expected result of each test |

## Running the tests

```
make test ENGINE=../my_engine                     # all 19 tests
make test ENGINE=../my_engine TESTS="t05 t11"     # only some (name prefixes)
make clean ENGINE=../my_engine                    # remove the build and results
```

The settings are at the top of the `Makefile`: set them there once (then `make test` is enough), or give them on the command line as above.

- `ENGINE`: the folder of your sources. All its `.cpp` files are compiled except those with a `main ()`.
- `EXCLUDE`: other sources to leave out, e.g. `HashJoin.cpp` while it does not compile.
- `ENGINE_FLAGS`: your compiler flags (default `-std=c++11`; the tests need C++11 or newer).
- `ENGINE_LIBS`: your link flags, e.g. `-pthread`.
- `ADAPTER`: the folder of `EnginePlans.h` (default `adapter`; see "The adapter").

If your engine needs settings other than the defaults, state them in the README of your submission (or submit your edited `Makefile`), so that we build it the same way.

Anything else your build needs, change in the `Makefile` itself. Keep this folder and your engine in paths without spaces.

Per test, `out/` holds `<test>.tsv` (what your WritePlan wrote, compared with `expected/<test>.tsv`) and `<test>.log` (what your engine printed). `make` ends with "Error 1" whenever a test did not pass; that is normal.

## What the tests expect of your engine

**The starter's interface**, from your `Iterator.h`: `Iterator * Plan::init () const`, and `Record * Iterator::next ()`, which returns NULL at the end. The kit deletes the root plan, the iterator and every `Record` that `next ()` returns; each plan deletes its input plans.

**Your plan classes**, in headers named as in the starter (`Scan.h`, `Sort.h`, `InStream.h`, `MergeJoin.h`, `Filter.h`, `Witness.h`, `Write.h`), with these constructors. For the argument types, copy `PlanTypes.h` into your engine's folder and include it in your plan headers; submit it with your code, so that your engine builds on its own. Do not change what is in it (you may add modes after ours). If your constructors differ, change the adapter instead (below).

**Every class and constructor of this table must exist before any test builds**, because the adapter names them all. Declare the ones you have not written yet as stubs first (a constructor with these arguments, an `init ()` that returns an iterator with no rows); their tests fail, the others run. In the starter, `FilterIterator::next ()` must also be changed to return a `Record *` first.

| Plan | Constructor |
|---|---|
| Scan | `ScanPlan (char const * path)`: reads the TSV table at `path`, e.g. `"data/students.tsv"` · `ScanPlan (unsigned long count, unsigned size)`: generates `count` random rows of `size` bytes, as the starter's does |
| Sort | `SortPlan (Plan * input, std::vector<int> keys, SortMode mode = PLAIN, int counted = ALL_ROWS)` |
| InStream | `InStreamPlan (Plan * input, std::vector<int> keys, SortMode mode, int counted = ALL_ROWS)` |
| MergeJoin | `MergeJoinPlan (Plan * left, Plan * right, std::vector<int> leftKeys, std::vector<int> rightKeys, JoinType type = INNER)` · `MergeJoinPlan (Plan * left, Plan * right, SetType type)` |
| Filter | `FilterPlan (Plan * input, int column, Op op, char const * value)`: keeps the rows whose column compares so with the value |
| Witness | `WitnessPlan (Plan * input)`: checks the operator directly inside it |
| Write | `WritePlan (Plan * input, char const * path)`: writes the result to `path`, e.g. `"out/t02_sort.tsv"` |

The argument types (`SortMode`, `JoinType`, `SetType`, `Op`, `ALL_ROWS`) and what each value means are in `PlanTypes.h`. Columns are 0-based positions, given as a `std::vector<int>`: `{2, 1}` is column 2, then column 1.

The generating **ScanPlan** is the starter's: keep it. No test here uses it; hidden tests may, to sort rows your engine generates (each row is then one value of `size` characters, written as one line).

**NULLs.** Both NULLs first and NULLs last are accepted, as long as you use the same one consistently. SQLite, for example, puts NULLs first in ascending order and last in descending order. Otherwise, follow SQLite's behavior for NULLs:

- Join predicates do not match NULL to NULL.
- Grouping, duplicate removal, and set operations treat NULLs as equal.
- Aggregates such as `count(A)` ignore NULL values of A.

Use the same convention consistently across sort, grouping, and merge join, and state which one you chose in your README.

**The memory hierarchy** is your `MemHierarchy.h`, as in the starter (`CACHE_SIZE`, `MEMORY_SIZE`, `SSD_SIZE`, `HDD_SIZE`, ...). The tests here run with your values. **The hidden tests also run your engine with other values.** They do it by rebuilding your engine with those values in place of the ones in your `MemHierarchy.h`, so:

- keep the file name `MemHierarchy.h`, its macro names and its `#pragma once` (the first line of the starter's file);
- take every size from these macros, wherever your code needs one; never write the number itself (`100000000`);
- your results must be the same whatever the values are.

**Optional plan** (extra credit, not tested here). To have it tested, set `CS764_HAS_HASH_JOIN` to 1 at the top of `adapter/EnginePlans.h`; left at 0, a test that builds the plan is reported UNSUPPORTED, not failed.

| Plan | Constructor |
|---|---|
| HashJoin | `HashJoinPlan (Plan * left, Plan * right, std::vector<int> leftKeys, std::vector<int> rightKeys, JoinType type = INNER)`, in `HashJoin.h`: the arguments and the output of MergeJoinPlan, on inputs that are not sorted |

## The witness

Self-testing with input and output witnesses (rubric section 4). In every test, here and hidden, each operator has a `WitnessPlan` directly on its input(s) and one directly on its output, all built with the one constructor `WitnessPlan (Plan * input)`:

```cpp
Plan * in     = new WitnessPlan (new ScanPlan ("data/students.tsv"));   // input witness of the sort
Plan * sorted = new SortPlan (in, {0});
Plan * out    = new WitnessPlan (sorted);                               // output witness of the sort
```

One WitnessPlan may play two roles: the output witness of the operator below it is also the input witness of the operator above it. A witness passes every row through unchanged, and fails (throws or asserts) when the operator it checks is wrong, e.g. a sort that loses rows or does not sort. Two designs are accepted:

- **Input and output witnesses (recommended):** the input witness records what it needs of the rows going in (for example their count and a checksum); the output witness checks the operator's output against that. The output witness gets no pointer to the input witness: it can reach it through the operator it wraps, whose input plan is that input witness (e.g. each plan keeps its input plans and lets WitnessPlan read them, by an accessor or as a `friend`). What the input witness recorded must then be kept where the output witness finds it, for example in the input WitnessPlan itself (a `mutable` member, since `init ()` is const) rather than only in its iterator.
- **One witness:** the witness on top of the operator checks both its input and its output by itself.

What it checks, and how, is yours to design; describe it in your README, with an example of it catching a broken operator.

## The file format

A table your ScanPlan reads, e.g. `data/students.tsv`: a header line of column names, then one row per line, values separated by a tab, `\N` for NULL.

A value is a string of printable characters; it may contain spaces, never a tab or a line break, and is never empty. The tables here are small; the hidden tests also use larger ones (values of up to a few hundred characters, up to 100 000 rows). A table may have no rows at all, only its header line.

```
id	name	year
1007	Gus	senior
1001	Ann	junior
\N	Kim	junior
```

A result your WritePlan writes, e.g. `out/t08_count_column.tsv`: the same, without the header line. A result with no rows is an empty file: WritePlan creates its file even when it writes nothing.

```
w	3
x	3
y	0
z	1
```

`expected/<test>.tsv` holds each test's expected result in this same format (no header line), and `tests/<test>.cpp` its plan. Your rows may come in another order, except on the columns a test says its result is sorted on. `TestPlans.h` states exactly how a result is compared; a number may be written with or without leading zeros, and a column of numbers may be sorted as strings or as numbers.

## The adapter

`adapter/EnginePlans.h` is the only place where the tests meet your classes. It declares the classes the tests construct, in `namespace cs764_tests`, and maps each one directly onto your class of the same name and constructor:

```cpp
class SortPlan : public ::SortPlan
{
public:
	SortPlan (Plan * input, std::vector<int> const & keys, SortMode mode = PLAIN, int counted = ALL_ROWS)
		: ::SortPlan (input, keys, mode, counted) {}
};
```

If your engine follows the table above, leave it as it is. If not, change the mapping there rather than your engine: another header or class name, other arguments. For example, if your sort takes a `bool distinct`:

```cpp
		: ::SortPlan (input, keys, mode == DISTINCT) {}
```

Your adapter is this one file; if it needs more code, any `.cpp` files in the adapter folder are compiled too (they include `TestPlans.h`, which includes `EnginePlans.h`). To keep it outside this folder, copy `adapter/` and set `ADAPTER=../my_adapter`. The adapter may only translate (names, arguments, file formats); every row must come from your operators. A plan your engine cannot build may throw `cs764_tests::Unsupported`; the test then counts as UNSUPPORTED, not passed.

If your ScanPlan or WritePlan uses another file format, `TestPlans.h` has a small TSV reader and writer for your adapter: `ReadTsv (path)` gives the rows of a table (each value a `Cell` with `null` and `text`), and `WriteTsv (path, rows)` writes rows in the result format.
