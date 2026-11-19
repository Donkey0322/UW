## Requirements
0. Verifying the sort operation – comparing input & output
1. Internal and external merge sort
2. Graceful degradation (into & beyond a single merge step)
3. Optimal comparison count: log 2 (N!) for N keys
4. [optional] Asynchronous read-ahead, forecasting
5. [optional] Cache-size runs in memory
6. [optional] Fast string comparisons (offset-value coding)
7. In-sort and in-stream duplicate removal, + verification
8. Merge join, intersection, difference, + verification

## MemHierarchy
Only main memory and HDD are required. Leveraging other tiers is a bonus. 

## Test Sets
I will release the test set in the middle of the semester. To help your code align with the tests, I want you to keep the same naming convention as the current set. Basically, all the plans that will be used are 
- Scan
- Sort
- Filter
- InStream
- Witness
- MergeJoin

Feel free to create other subplans below each plan, but don't change the main plan it's implementing. For example, in-sort duplicate removal should be implemented in the sort iterator. 

The exact arguments passed to each plan are your choice. My test cases released later may not align with the exact implementation you did, but it should be an easy fix for you to adapt them to your code. You only need to follow the fixed naming for the plans for now. I strongly recommend that you write a README in your implementation and provide examples of how to run different plans with your implementation. 

## List of queries we want to execute with your implementation
1. “from students s, enrollment e
where s.id = e.id” -- merge join
2. “from students s, enrollment e
where s.year = ‘junior’ and e.grade = ‘D’ and s.id = e.id”
3. “from students s left join enrollment e on s.id = e.id”
4. “from students s, enrollment e, courses c
where c.no = e.no and s.id = e.id” -- two merge joins
5. “count (A) group by B” – beware of “A is null”
6. “count (distinct A) group by B” – two operators
7. “count (distinct A), count (distinct B) group by C” – extra!
8. “select * from students s where not exist (
select * from courses c where c.name like “*database*”
and not exist (
select * from enrollment e
where e.no = c.no and e.id = s.id))” – extra, extra!!

## What's in this directory
A naive in-memory bubble sort is implemented. I use the Write plan to write the final results to a file just for demo. Filter is left as the original starter code and is not compiled; it still returns `bool` from `next ()` and needs to be updated to return `Record *` before it can be used. Also, it only contains a fixed-size, one-column record. You should handle composite keys in your implementation. The way to write them is your choice. I also implemented a separate Record class to represent a record, so some of the skeleton code I provided uses it, but feel free to change that if you want.

The paragraph above is the instructor's description of the starter code. The in-memory bubble sort has since been replaced; see the status section below. Plan names are unchanged: `Scan`, `Sort`, `Filter`, `InStream`, `Witness`, `MergeJoin`. `Filter::next` returns `Record *`. Filter, InStream, and MergeJoin construct with the official signatures and throw `PlanError` instead of returning an empty result.

## Implementation status

### Done in this phase

- In-memory sort is a hand-written bottom-up merge sort. It does not call `std::sort` or `std::stable_sort`.
- The sort orders `Record *` and keeps every duplicate. There is no distinct operator.
- Each `SortIterator` keeps its own input count, output count, produced count, and key-comparison count.
- The driver accepts `--count`, `--size`, `--input`, `--output`, `--seed`, and `--help`.
- The fixed-length execution plan is still Scan → Sort → Write. TSV runs are Scan → Witness → Sort → Witness → Write.
- `ScanPlan(path)` reads a TSV table. `SortPlan(input, keys)` sorts those columns in memory. `WitnessPlan` checks a plain sort. `WritePlan` writes TSV without a header.
- `make test` runs the fixed-length tests and `tests/test_tsv_sort.py`. `make test-sanitizer` rebuilds both with AddressSanitizer and UndefinedBehaviorSanitizer.

### Not done

- External sort, disk spill, and multi-pass merging.
- Graceful degradation past one in-memory merge.
- Duplicate removal, grouping, `COUNT`, and `COUNT_DISTINCT`. Those `SortPlan` / `InStreamPlan` modes throw.
- Join, set operations, and a complete `Filter`. Their constructors exist and `init()` throws.
- Asynchronous read-ahead, cache-sized runs, and offset-value coding.
- The query list in the instructor section above (joins, grouping, counts, nested `not exists`).

## Build, run, and test

Compilation is `g++ -g -Og -D_DEBUG -Wall -std=c++11 -pedantic`. `-std=c++11` replaces `-ansi` because the public tests use C++11 brace initialization for key lists. The Makefile compiles a one-line program whose text is `#include <cstdio>`, produced with `printf '\043include <cstdio>\n'` so the `#` is not eaten or left as a backslash. Only when that probe fails, and the SDK copy of the header exists, does the Makefile add `-I$(xcrun --show-sdk-path)/usr/include/c++/v1`. A compiler that already finds `<cstdio>` does not get the extra flag. The public Makefile does not run that probe, so on this machine it needs the same include:

```bash
make test ENGINE="$PWD" TESTS="t01 t02 t03" \
    ENGINE_FLAGS="-std=c++11 -I$(xcrun --show-sdk-path)/usr/include/c++/v1"
```

```bash
make
./Test.exe --count 100 --size 8 --seed 1 --output output.txt
./Test.exe --input input.txt --size 8 --count 1000 --output sorted.txt
./Test.exe --help

make test
make test-sanitizer
make clean
```

`make test` builds `Test.exe` and `IteratorTest.exe`, runs the iterator tests, then runs `tests/test_in_memory_sort.py` and `tests/test_tsv_sort.py`. It does not write `output.txt` in the project directory. The fixed-length Python tests compare the program's output with `sorted()` from the Python standard library. The TSV tests check the multiset of full rows and that the requested keys are in order, with NULL before every string. They do not require a particular order among equal keys, except for one explicit stability case. A failure exits non-zero.

`make test-sanitizer` is separate. It compiles with `-fsanitize=address,undefined -fno-sanitize-recover=undefined -fno-omit-frame-pointer -O1` and runs the same tests. `-fno-sanitize-recover=undefined` is there because this compiler's UndefinedBehaviorSanitizer otherwise prints the diagnostic and still exits 0. The recipe also runs an empty AddressSanitizer probe with `ASAN_OPTIONS=detect_leaks=1`. On the machine used for this phase, that probe reports `detect_leaks is not supported`. A clean sanitizer run therefore does **not** mean leaks were checked. Do not treat leak detection as passed unless the probe says otherwise and a leak-enabled run of the real tests is clean.

`./Test.exe` with no arguments still generates 100000 records of 8 bytes with seed 1 and writes `output.txt`. That default is the demo, not the test suite.

## Command line

| Option | Meaning |
| --- | --- |
| `--count N` | How many records to generate. In file mode, the maximum number to read. `0` is legal. |
| `--size N` | Record length in bytes. Must be an integer from 1 through 2^32-1. |
| `--input PATH` | Read a fixed-length text file instead of generating records. |
| `--output PATH` | Destination for sorted records. Default: `output.txt`. |
| `--seed N` | Seed passed to `srand` before generation. Default: `1`. Must fit in `unsigned int`. |
| `--help` | Print usage and exit 0. Checked before other arguments are validated. |

`--name value` and `--name=value` are both accepted. Illegal numbers, negatives, `--size 0`, a missing option value, an unknown option, an unexpected argument, and a file that cannot be opened are errors. The process writes `error:` to stderr and exits non-zero. Those argument and open failures do not write a sort-stats line and do not leave a new output file behind.

A directory is not a readable input. `fopen` of a directory can succeed and the first `fgetc` then returns `EOF` with `ferror` set; that is a read error, not an empty file. Clean end of file is unchanged: a short file is sorted as-is, `--count` still stops early, and a trailing fragment shorter than `--size` is dropped.

Output is successful only after every `fwrite`, every `fputc`, and the final `fflush` / `fclose` succeed. A full stdio buffer can make `fwrite` fail during a record. A short run stays in the stdio buffer until the input is exhausted. `WriteIterator::next` flushes and closes when its child returns `NULL`, before it returns `NULL` itself, so a caller that only loops on `next()` sees a flush error. The public test runner does that: it calls `next()` until `NULL`, deletes each record, then deletes the iterator. It does not call `run()` or `commit()`.

`commit()` still performs that same final check. It is optional and may be called more than once. After a successful close it does nothing. After a failed close it reports the same error again. `Iterator::run` still calls `commit()` after the loop; that second call does not decide whether the write succeeded. Destructors close a file that is still open and do not throw, including when the caller stops before end of input. The record being written is deleted by `WriteIterator::next` before that exception leaves, so the caller does not free it again. `PlanError` derives from `std::exception`, so that runner can catch it.

The same `--count`, `--size`, and `--seed` reproduce the same generated records. `--seed` does not change the bytes read from `--input`. Generation uses the existing `srand` / `rand` path inside `Record::fillRandom`.

Records are raw bytes, not null-terminated C strings. `Record::write` appends a newline. `Record::read` skips `\n` and `\r` and is not part of the key. A trailing fragment shorter than `--size` is not a record.

### `--count` when `--input` is set

`--count` is a cap, not a required file length.

- Reading stops after `--count` complete records, or at end of file, whichever comes first.
- A shorter file is success. The records that were actually read are sorted, and the sort statistics use that smaller number.
- Bytes past the cap are not read.
- `--count 0` reads nothing, even when the file is non-empty, and sorts an empty run.
- An incomplete final record (fewer than `--size` payload bytes before EOF) is dropped. It is not an error.

Without `--input`, `--count` is the exact number of random records to generate.

## Merge sort and ownership

`SortIterator` pulls every record from its child, sorts the `Record *` vector, and then destroys that child iterator. Each accepted pointer is appended with `push_back`. That is amortized O(1) and grows the pointer buffer geometrically. If that allocation fails, the pointer is not stored; the constructor's existing catch deletes the record, and the local owner deletes the child plus the records already accepted. The child pointer is held by that local owner, not stored on the iterator. `next()` and the destructor therefore cannot use the child after it has been deleted.

`next()` returns a `Record *` and transfers ownership to the caller. The slot in the vector is cleared at that moment. `Iterator::run` deletes every record it receives. If the iterator is destroyed early, the destructor deletes only the records that `next()` has not yet returned. Destroying it without calling `next()`, or after a partial consume, or calling `next()` again after `NULL`, does not free a record twice and does not keep the caller's pointer.

The algorithm is a bottom-up stable merge sort:

- One auxiliary array of N `Record *` is allocated once and reused for every merge. It is not reallocated per merge.
- The array holds aliases of the pointers in the sorted vector. It does not own those records, and it is released before the caller starts consuming output.
- Equal keys stay in their earlier order (`compare <= 0` keeps the left record). Equal records are not removed.
- N = 0, N = 1, odd N, and N that is not a power of two are ordinary cases. N < 2 returns immediately and does not allocate the auxiliary array.

Time is O(N log N). Loading the pointer vector is O(N) appends and O(log N) buffer growths, not one reallocation per record. Each record still has its own payload allocation (`new byte[size]`); that cost is separate from growth of the pointer vector. Extra space during the sort is Θ(N) pointers: the input vector plus one auxiliary vector, about `2N * sizeof(Record *)` bytes of pointer storage on top of the records themselves (the auxiliary vector is freed when the sort returns). On this 64-bit platform a pointer is 8 bytes, so the auxiliary array is `8N` bytes for N >= 2.

### What `MEMORY_SIZE` does and does not cover

`MEMORY_SIZE` in `MemHierarchy.h` is 100000000 bytes. The sort refuses an input when the sum of `Record::size()` payloads exceeds that value, prints an `error:` line, and exits non-zero.

That sum is only the payload. It does not include:

- the `Record` object or the `new byte[size]` allocator overhead
- the `std::vector<Record *>` that owns the run
- the auxiliary pointer array (`N * sizeof(Record *)` during the sort)
- file buffers, plan objects, or other process memory

Crossing `MEMORY_SIZE` is fatal for this phase. There is no spill. The records read so far are deleted before the process exits. The surrounding `Plan` objects are not destroyed on that path, because `FinalAssert` calls `exit`. This phase does not claim that `MEMORY_SIZE` bounds the process.

For this implementation, each pass performs at most N-1 key comparisons and there are `ceil(log2(N))` passes, so

```text
comparisons <= (N - 1) * ceil(log2(N))    for N >= 2
comparisons == 0                          for N < 2
```

A sort that fell back to quadratic behavior exceeds that bound on the tested sizes. The automated tests use the bound for that purpose.

## Comparison statistics

Statistics belong to one `SortIterator`. There is no process-wide comparison counter.

| Field | Meaning |
| --- | --- |
| `input` | Records pulled from the child iterator. |
| `output` | Records in the sorted result. Duplicates are kept, so this equals `input`. |
| `produced` | How many of those `next()` had returned when the iterator was destroyed. |
| `comparisons` | Calls this sort made to `Record::compare`. |

A comparison made by a test, by `Iterator::run`, or by another `SortIterator` is not added. Two live sort iterators keep separate counts. The counts are available from `inputCount()`, `outputCount()`, `producedCount()`, and `comparisonCount()`.

When the iterator is destroyed it writes one stderr line:

```text
sort-stats input=<N> output=<N> produced=<P> comparisons=<C> log2_n_factorial=<L>
```

For N >= 2 it also writes

```text
sort-stats-ratio comparisons_over_log2_n_factorial=<C/L>
```

`L` is `log2(N!)`, computed as `sum(log2(k))` for k from 2 through N. It is the information-theoretic lower bound on the **worst-case** number of comparisons required to sort N distinct keys in the comparison model. It is not a quota for every input. An already-ordered or heavily duplicated input can use fewer comparisons than `log2(N!)`. The worst input for this merge sort can use more, up to the `(N-1)*ceil(log2(N))` bound above. The program does not print the ratio when N is 0 or 1, because `log2(N!)` is 0 there and the ratio would divide by zero.

These lines go to stderr. The output file contains only records.

## TSV tables and keyed sort

`ScanPlan(count, size)` and `ScanPlan(count, size, path)` are the fixed-length reader and generator from the first phase. `ScanPlan(path)` is the only constructor that parses TSV. A fixed-length file is not treated as TSV, and a TSV file is not read as fixed-width bytes.

A TSV table starts with a header line of column names. That line is not a row and is not written. Each later line is one record, columns separated by tabs. A field whose text is exactly `\N` is NULL. NULL is not an empty string, and an empty field is a format error. Lines may end in LF or CRLF. A table with only a header is legal and produces an empty output file. A data line with a different column count throws `PlanError` (`tsv format error: ...`).

`WritePlan` writes each record with `Record::write`. A TSV record is tabs, `\N` for NULL, and a newline. There is no header. Fixed-length records are still the raw bytes plus a newline. Zero TSV rows still create the output file.

`SortPlan(input, keys, mode, counted)` sorts in memory with the same bottom-up merge sort. Only `PLAIN` is implemented. Any other mode throws `PlanError` and does not return an empty table. `keys` is most-significant column first: `{0}` or `{2, 1}`. The whole `Record` moves, so columns that are not keys stay with the row. Equal keys keep their earlier order, and duplicate rows are kept. A negative key, or a key past the header width, throws `invalid sort key`.

NULL sorts before every non-NULL string, in every key column. Non-NULL values compare as raw strings (`memcmp` of the common prefix, then the shorter string). They are not compared as numbers. This is the same rule for every column.

`comparisonCount` counts one comparison per key tuple, including a fixed-length whole-record comparison. `fieldComparisonCount` counts how many columns those tuples actually examined. A tuple stops at the first differing column. Witness checks call `Record::compareKeys` and are not added to either counter. The stderr line `sort-stats-fields field_comparisons=` reports the column count. The existing `comparisons=` field remains the tuple count.

```bash
./Test.exe --tsv --input students.tsv --keys 2,1 --output sorted.tsv
```

## Witness

`WitnessPlan(input)` passes every row through unchanged. When its child is a plain `SortPlan`, that execution both checks the sort and publishes a summary of the rows it actually emitted. A sort above it reads that summary, so one witness can sit between two sorts:

```text
Witness(Sort(Witness(Sort(Witness(Scan), {0})), {1}))
```

The summary is a row count and two 64-bit fingerprint sums. It does not keep the rows. Each `init()` builds a new summary inside that iterator. The sort copies the input witness's summary when it finishes draining that iterator, and the output witness reads the copy stored on that same sort iterator. A second `init()`, or a second iterator on the same plan, does not add to the first summary. The fingerprint encodes the whole record: a tag for fixed-length versus TSV, the column count, and for each column a NULL tag or the length plus the bytes. NULL, column boundaries, and string length are all inside that encoding.

The check runs when `next()` receives end of input. It does not wait for `commit()`, and the destructor does not throw. If the inner check throws, that summary stays incomplete, so the outer sort does not treat it as a finished correct input. `WitnessIterator::sortVerified()` is that iterator's own result. `WitnessPlan::sortVerified()` is only the newest iterator: `init()` clears it, and an older iterator finishing does not set it again.

`SortPlan`, `WitnessPlan`, and `WritePlan` pass `columnCount()` through. A key is checked against that width when the sort is constructed, including an empty table or a single row that never compares.

- Adjacent output rows are in order on the sort keys. This walk is not a second sort of the input.
- The output row count matches the input witness.
- The two fingerprint sums match. A lost row, an extra row, a changed field, or a changed duplicate count changes the count or a sum.

The sums are 64-bit wrapping additions of two independent hashes. Different multisets can still collide. This is not a mathematical proof of equal contents. `tests/test_tsv_sort.py` compares the full rows with a Python `Counter`. The negative iterator tests ask `SortPlan::setDefect` to disorder the sorted rows, drop the last row, or change a non-key field, and require `WitnessPlan` to throw `rows out of order`, `row count changed`, or `row contents changed` without setting `sortVerified()`.

## Tests

`IteratorTest.cpp` builds a `SortIterator` directly and checks:

- full consumption, including a second `next()` after exhaustion inside the helper
- destruction with no consumption
- destruction after a partial consumption
- `next()` after the run is exhausted
- N = 0 and N = 1 comparison counts of 0
- the 3-record hand trace `c a b` (3 comparisons)
- two iterators alive at once, with a later `Record::compare` in the test that must not change either count
- a child that throws after producing two records, checked with live `Record` and iterator counters
- loading 1024 records, checking that payload allocations equal the record count while pointer-buffer reallocations stay within a logarithmic bound
- one TSV tuple comparison that examines two columns, counted separately from the tuple
- a stable TSV sort checked by `next()` alone, with the witness flag set only after the last row
- witness failures for a disordered sort, a dropped row, and an edited non-key field
- early destruction of a witness, which must not count as verified
- a TSV column-count error and an invalid key, both through `next()` or the sort constructor, with live records released
- two full runs of one witness plan, a second run that has not finished, interleaved iterators, and an older iterator finishing after a newer `init()`
- a successful witness run followed by a dropped row, which must not stay verified
- a witness between two sorts, including an empty table and a single row, with each sort's comparison count unchanged by the witness
- an invalid key on an empty table, a single row, and a sort whose input is already another sort or witness
- a write-open failure and a flush failure, also checked with those counters
- writes driven only by `next()`, with no `run()`: a correct result file, a 3-by-1-byte flush failure under `RLIMIT_FSIZE=0`, the same failure through a wrapper that only forwards `next()`, and repeated `next()` / `commit()` after a successful end
- clean EOF versus `ferror`, including a directory input

`tests/test_in_memory_sort.py` writes known fixed-length files, runs `Test.exe`, and requires the output sequence to equal Python `sorted()` of the same records. Sizes include 0, 1, 2, 3, 7, 10, 29, 100, 576, and 1000, plus already sorted input, reverse input, all-equal input, many duplicate keys, long shared prefixes, and record lengths 1, 15, and 64. It also checks the hand-counted comparison totals, the merge-sort upper bound, `log2(N!)`, seed reproducibility, and the error exits listed above.

`tests/test_tsv_sort.py` builds its own expected rows with the Python standard library. It checks one key, a compound key, stable ties, NULL, duplicate rows, a long shared prefix, a value that contains a space, an empty table, a single row, CRLF, a bad column count, and an invalid key.

## Known limitations

- The sort is in-memory only. Above `MEMORY_SIZE` payloads it exits. It does not merge from disk.
- `MEMORY_SIZE` is not a cap on total allocations. Pointer vectors and `Record` overhead sit outside it.
- The memory-limit failure path uses `exit`, so the `Plan` objects for that failed run are not destroyed.
- The witness fingerprint can collide. It is not a proof that two multisets are equal. The Python oracle compares the full rows.
- `DISTINCT`, `COUNT`, `COUNT_DISTINCT`, `InStreamPlan`, `MergeJoinPlan`, and `FilterPlan` throw `PlanError` from `init()`. They do not produce an empty result.
- Fixed-length records are still one byte string compared with `memcmp`. TSV keys are the selected columns, NULL first, then raw string order.
- Random generation is C `rand` after `srand`. Only the `unsigned int` seed is significant.
- The Python oracle compares record bytes. It does not rebuild `rand()`, so generated runs are checked by repeating the same seed and by checking the statistics bound, while file runs are checked against `sorted()`.
- LeakSanitizer is not available on this platform. Record ownership on the exception paths is checked with live-object counters.
- Stopping before end of input closes the output file from the destructor. That path does not throw, so a flush error is reported only by `next()` at end of input or by `commit()`.
