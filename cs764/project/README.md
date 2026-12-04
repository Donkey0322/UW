# CS764 Final Project

This submission implements the iterator-based query engine, stable internal and external merge sort, and Query 1–6. The required interfaces retain the names `Scan`, `Sort`, `Filter`, `InStream`, `Witness`, and `MergeJoin`.

## Quick start

Use GNU Make, a C++11 compiler available as `g++` (Clang is supported), POSIX threads, and Python 3 with its standard library. Run these commands from the extracted project root.

```sh
make
./Test.exe --count 100 --size 8 --seed 1 --output output.txt
make test-public
make query1
make test
```

`make test-public` runs the instructor’s **19 original C++ tests** from `tests/public/`, using their original Makefile, fixtures and expected outputs. The runner verifies the stored checksums before building. `make test` runs the project’s regression suite and then those same 19 instructor tests.

## Required features

| Feature | Implemented scope | Run | Verification |
| --- | --- | --- | --- |
| Scan, write and filter | Fixed-length records, TSV with NULLs, header-free output, nine filter predicates | `make query2` for filters and TSV, or the fixed-length command above | `make test-public` (t01, t18–t19), `make test-regression` for all predicates |
| Merge sort | Stable internal and external sort with single and multi-round spill, graceful degradation and per-sort `MEMORY_SIZE` accounting | `./Test.exe --tsv --input queries/data/students.tsv --keys 2,1 --output sorted.tsv` | `make test-regression` checks spill boundaries, run sizes, independent allocation peaks, comparisons and the reported log₂(N!) reference |
| DISTINCT and COUNT | In-sort and in-stream full-row duplicate removal, COUNT(*) and COUNT(column) on single or compound groups | `make test-public` (t04–t08) and `make query5 query6` | Instructor outputs, full-row Python oracles and Witness. COUNT(column) ignores NULL values |
| Merge joins | INNER, LEFT/RIGHT/FULL OUTER, LEFT/RIGHT SEMI and LEFT/RIGHT ANTI | `make test-public` (t09–t14) | Instructor outputs and regression oracles for all eight variants |
| Set operations | TSV UNION, INTERSECT and DIFFERENCE on sorted full rows | `make test-public` (t15–t17) | Instructor outputs and full-row Python oracles |
| Witness and boundary coverage | Input summaries and operator-specific checks at EOF | `make test` | Exact-output oracles complement Witness fingerprints. Cases cover empty, single, constant, duplicate, ordered and reversed inputs, compound keys, NULLs, and the memory boundary |

## Query 1–6

Each target writes a header-free TSV to `queries/out/qNN.tsv` and reports `verified 1` on stderr after its output Witness checks succeed. Run `make test-queries` for each plan’s dedicated tests, including full-output oracles and small-budget spill cases.

| Query | Plan | Run | Dedicated test |
| --- | --- | --- | --- |
| 1 | Students ⋈ enrollment on student ID | `make query1` | `tests/test_query01.py` |
| 2 | Filter junior students and D grades, then join | `make query2` | `tests/test_query02.py` |
| 3 | Left outer join students to enrollment | `make query3` | `tests/test_query03.py` |
| 4 | Join students to enrollment, then join courses on course number | `make query4` | `tests/test_query04.py` |
| 5 | COUNT(A) GROUP BY B | `make query5` | `tests/test_query05.py` |
| 6 | COUNT(DISTINCT A) GROUP BY B using two operators | `make query6` | `tests/test_query06.py` |

Standalone `COUNT_DISTINCT` and the historical optional Queries 7–8 are unimplemented.

## Extra credit

| Feature | Implemented scope and limits | Run and verify |
| --- | --- | --- |
| Async read-ahead / forecasting | **Partial.** Optional worker for one final-merge run, with synchronous fallback. Some operators forecast the next output row size. Advanced forecasting and async intermediate merges are unimplemented | `make test-read-ahead`, `make bench-read-ahead` |
| Offset-value coding | **Partial.** Optional OVC for final streaming merge with budget fallback. Run generation and intermediate merges use ordinary comparisons | `make test-ovc`, `make bench-ovc` |
| Cache-sized runs | Implemented in memory. Contiguous subruns use a logical cache workset estimate. Hardware cache residency is unmeasured | `make test-cache-runs`, `make bench-cache-runs` |
| Adaptive sort | Implemented per batch. Detects monotonic ranges and skips ordered merges. External natural runs across batches are outside this scope | `make test-adaptive`, `make bench-adaptive` |
| Hash join | **Partial.** In-memory TSV INNER with unsorted inputs. External hash join and other variants are unimplemented | `make test-hash-join`, `make bench-hash-join` |
| Multi-tier merge sort | **Partial.** Resident memory plus SSD/HDD run placement, logical quotas and mixed-tier merge. Both disk tiers share `HDD_PAGE_SIZE`. Per-tier tuning, migration and hardware speedup measurements are outside this scope | `make demo-storage-tiers`, `make test-storage-tiers`, `make bench-storage-tiers` |

The source tar includes the code, fixtures, tests and recorded benchmark tables. Benchmark Git provenance is marked `unavailable` when the source tree has no Git metadata. Benchmark commands write new measurements to their documented paths in the extracted tree.

## Build, run, and test

Compilation is `g++ -g -Og -D_DEBUG -Wall -std=c++11 -pedantic`. `-std=c++11` replaces `-ansi` because the public tests use C++11 brace initialization for key lists. The Makefile compiles a one-line program whose text is `#include <cstdio>`, produced with `printf '\043include <cstdio>\n'` so the `#` is not eaten or left as a backslash. Only when that probe fails, and the SDK copy of the header exists, does the Makefile add `-I$(xcrun --show-sdk-path)/usr/include/c++/v1`. A compiler that already finds `<cstdio>` does not get the extra flag. `tools/run_public_tests.py` does not probe the SDK itself. `make test-public` passes the flags this Makefile already computed, so the path is not written into the runner.

```bash
make
./Test.exe --count 100 --size 8 --seed 1 --output output.txt
./Test.exe --input output.txt --size 8 --count 1000 --output sorted.txt
./Test.exe --help

make test-regression
make test-public
make test-public TESTS="t02 t09"
make test
make test-public-sanitizer
make test-sanitizer
make clean
```

`make` and `make queries` need `g++` with C++11. The Python checks need `python3` and its standard library only. They do not need pytest or Ruff.

`make test-regression` is the previous `make test` body. It builds `Test.exe`, `IteratorTest.exe`, and `Query.exe`, runs the iterator tests, then the operator suites and `tests/test_query01.py` through `tests/test_query06.py`. It does not write `output.txt` in the project directory. The fixed-length Python tests compare the program's output with `sorted()` from the Python standard library. The TSV tests check the multiset of full rows and that the requested keys are in order, with NULL before every string. They do not require a particular order among equal keys, except for one explicit stability case. A failure exits non-zero. `make test-queries` runs only the six query files. `make queries` builds `Query.exe`. `make query1` through `make query6` run the files in `queries/data/` and write header-free TSV under `queries/out/`.

`make test` runs `test-regression` and then the 19 official tests, in that order, including under `make -j test`. Either failure makes `make test` non-zero. The two suites are not run at the same time, because some checks count a shared temporary directory.

## Official public tests

The released suite is stored unmodified in `tests/public/`. `tests/public/ORIGIN.md` and `tests/public/SHA256SUMS` are repository files, not files from that package. `SHA256SUMS` is the SHA-256 of each official file. The runner refuses to start when a stored file does not match. Nothing in the run reads the original download, and a clean checkout does not need a pre-existing `build/` directory.

`make test-public` builds and runs the instructor’s 19 original C++ tests. These tests cover basic scan, sort, duplicate removal, grouping, merge join, set operations, and filter. Passing them does not mean the rubric is complete. `FAIL`, `UNSP` / `UNSUPPORTED`, a missing test, a repeated result, an unknown result, or a non-zero `make` status is a failure. A line that only says `N of N tests passed` is not treated as success. A `TESTS` prefix that matches nothing fails before any test runs; it is not skipped and it does not expand to the full suite. `TESTS="t02 t09"` runs the tests whose names start with those prefixes.

`make test-public-sanitizer` builds the suite and the engine with the same AddressSanitizer and UndefinedBehaviorSanitizer flags as `make test-sanitizer`. Its work directory is `build/public-tests/sanitizer`. The ordinary run uses `build/public-tests/plain`. Each run writes `runner-stdout.txt`, `runner-stderr.txt`, and `runner-summary.txt` in that work directory, and the suite writes `out/` and its own `build/` there. Those directories are removed by `make clean`. `make clean` does not remove `tests/public/`, `queries/data/`, or the CSV files under `bench/`.

Leak detection is still not a pass when the probe reports that LeakSanitizer is unsupported. An operator-new failure injection that AddressSanitizer did not run is still not a pass. A sanitized graceful run still writes `bench/graceful/boundary-sanitizer.csv` and does not replace `bench/graceful/boundary.csv`.

`make test-sanitizer` compiles with `-fsanitize=address,undefined -fno-sanitize-recover=undefined -fno-omit-frame-pointer -O1`, runs the same regression tests, and then runs the official suite under those flags. `-fno-sanitize-recover=undefined` is there because this compiler's UndefinedBehaviorSanitizer otherwise prints the diagnostic and still exits 0. The recipe also runs an empty AddressSanitizer probe with `ASAN_OPTIONS=detect_leaks=1`. On the machine used for this phase, that probe reports `detect_leaks is not supported`. A clean sanitizer run therefore does **not** mean leaks were checked. Do not treat leak detection as passed unless the probe says otherwise and a leak-enabled run of the real tests is clean.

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

- One auxiliary array of N `Record *` is allocated once and reused for every merge that needs it. It is not reallocated per merge. A monotonic batch does not allocate it.
- The array holds aliases of the pointers in the sorted vector. It does not own those records, and it is released before the caller starts consuming output.
- Equal keys stay in their earlier order (`compare <= 0` keeps the left record). Equal records are not removed.
- N = 0, N = 1, odd N, and N that is not a power of two are ordinary cases. N < 2 returns immediately and does not allocate the auxiliary array.
- Only the prefix that `sortRows` was asked to sort is touched. A spill of the first `count` rows does not reorder the records past that prefix.

Time is O(N log N). Loading the pointer vector is O(N) appends and O(log N) buffer growths, not one reallocation per record. Each record still has its own payload allocation (`new byte[size]`); that cost is separate from growth of the pointer vector. Extra space during the sort is Θ(N) pointers: the input vector plus one auxiliary vector, about `2N * sizeof(Record *)` bytes of pointer storage on top of the records themselves (the auxiliary vector is freed when the sort returns). On this 64-bit platform a pointer is 8 bytes, so the auxiliary array is `8N` bytes for N >= 2.

### What `MEMORY_SIZE` covers

`MEMORY_SIZE` in `MemHierarchy.h` is the accounted working memory of **one `SortIterator`**. It is not shared with other operators in the pipeline, and it is not a cap on allocator overhead or on the process RSS.

A record is charged as `sizeof(Record)`, plus the fixed byte array, or for TSV the field-vector buffer and each string that is actually on the heap (`capacity() + 1`). Bytes kept inside a short string are already inside the field object and are not added again. An all-NULL row still costs the record object and its field objects. The sort also charges the live capacity of the pointer vector until that buffer is freed (`clear()` does not free it), the new and old pointer buffers together while the vector grows, the in-memory auxiliary array while a batch is sorted, each open run's reader or writer object and its `HDD_PAGE_SIZE` buffer, the records those runs are holding, the cursor and heap capacities, one manifest window of at most fan-in entries, and the temporary directory path's heap block from the moment that directory is created. Releasing a charge before the matching `delete` is an error.

The batch size is chosen while reading. Before a row is accepted, the input reports one of three results: the next row's accounted size, end of input, or that the size cannot be known. A known size is accepted when that record, the pointer growth, and the auxiliary array fit. COUNT also requires the aggregation of that resident batch. The auxiliary array is released before a group is opened, so it is not added to the aggregation. The aggregation peak is the rows and the pointer buffer plus one projected key, or that set after one consumed row is released plus one key and the aggregate output. The previous key is released before the next key is allocated, so those two keys are not added together, and the writer is not part of the peak. The projected key keeps the key field objects and the string heaps of the key columns. The scan reports each column's heap with the row size, so a long value that is not a key is not charged as key state. Charging every string heap to the key is only the bound used when a source cannot name the columns. If that bound fits, the real key fits. If it does not, and the key is only some of the columns, the bound is not a refusal: the record is loaded once the record itself fits, and the key measured from that row decides. When every column is a key, the bound is the whole string heap and a miss remains a refusal. The batch keeps the row count, the minimum and maximum row size, the record kind, and the largest key and output sizes, and updates them as each row is committed. A row that has not been committed is applied only to that one decision. If the sort fits but that aggregation does not, the row is refused and the current batch is spilled while the writer still fits. A spill buffer is reserved as well while a later row might still force a run. The first spill also reserves the directory path's heap block, which is allocated after the auxiliary array is released and stays live beside the writer. Once that string has been created and charged, later spills do not reserve it again. The writer reservation is dropped only when nothing has been spilled and the unread input fits without it, including that COUNT aggregation. If a further row does not fit, the batch is written while the writer still fits beside it; dropping the reservation does not by itself make that spill fail. End of input does not spill a batch that is still in memory.

A TSV scan learns the size by counting the next line and rewinding. It does not use the largest row seen so far. It retains at most that one row, and only when the size fits in the room the sort can charge. The rest of the file stays on disk, so the scan is not a second copy of the batch. The retained row is charged when `next()` hands it to the sort. A witness forwards the same answer and does not copy the row while peeking. Fixed-length input reports `sizeof(Record)` plus the record width. A source that cannot report a size still spills a non-empty batch before the next read. That fallback is not the TSV path.

A row that does not fit even by itself — the record plus one pointer exceeds `MEMORY_SIZE` — throws `PlanError` (`a record does not fit in MEMORY_SIZE`). A batch that is only temporarily full is spilled. If that spill cannot be done, the error is `minimum spill working set does not fit in MEMORY_SIZE`, not the single-record error. The minimum set of two merge inputs uses the merge error. Those paths delete the records and temporary files they own. They do not call `exit`.

The ledger is this sort's `operator new` / `new[]` requests. It does not include `malloc` inside `FILE`, allocator headers, other operators, or the process RSS. The record returned by `next()` is dropped from the ledger as it is handed to the caller; while the replacement record is being read, both are charged.

For an in-memory batch with adaptive mode off, each pass performs at most N-1 key comparisons and there are `ceil(log2(N))` passes. Adaptive mode can also spend N-1 detection comparisons and one boundary comparison on each of at most N-1 merges. Those comparisons are inside the bound, not excluded from it:

```text
comparisons <= (N - 1) * ceil(log2(N))           for N >= 2, adaptive off
comparisons <= (N - 1) * (ceil(log2(N)) + 2)     for N >= 2, adaptive on
comparisons == 0                                 for N < 2
```

A sort that fell back to quadratic behavior exceeds that bound on the tested sizes. The automated tests use the adaptive bound for inputs that stay in one memory batch. Cases that check the original merge-sort comparison counts run with adaptive mode off. A spilled sort adds the k-way merge comparisons on top of the batch bound. An external sort of a sorted file is not required to use only N-1 comparisons: that exact count is one monotonic batch.

### Adaptive batch sort

`SortPlan::setAdaptiveEnabled(false)` turns the fast path off for that plan only. The default is on. There is no process-wide switch. `Test.exe --adaptive off` and an optional `adaptive=off` token on the external driver's existing sort commands do the same thing. Leaving the flag out keeps the default.

On a batch range `[0, N)`:

- N < 2 does nothing.
- Adjacent rows are compared with the full sort key. One comparison updates both "non-decreasing" and "strictly decreasing". Detection stops when both are impossible.
- A non-decreasing range, including equal keys, keeps its order and does not allocate the auxiliary array. For N >= 2 that is exactly N-1 comparisons.
- A strictly decreasing range reverses the `Record *` values in `[0, N)` and does not allocate the auxiliary array. That is also N-1 comparisons.
- A decreasing range that contains an equal key is not reversed. Reversing it would swap the original order of those equal rows. It uses the stable merge instead.
- Before merging two adjacent sorted runs, their boundary is compared. If the left run's last key is less than or equal to the right run's first key, the merge is skipped. The row vector stays the source for the next pass. Equal keys keep the earlier row.

`make test-adaptive` checks correctness, stability, the untouched suffix, external budgets, and comparison counts. `make bench-adaptive` writes `bench/adaptive/stats.csv` and does not replace the other bench tables. A sorted, all-equal, or strictly descending batch that fits in memory uses N-1 comparisons. Random distinct keys pay for the failed boundary checks; that extra cost is part of the comparison count, not a reason to ignore it. The check is the comparison count, not wall-clock time.

This is an adaptive merge inside one batch: a memory-sized sort, a spill prefix, a full spill batch, or the last resident batch. It does not build natural runs across the whole external input, and it does not change admission, spill, the manifest, fan-in, or the merge schedule. Nothing here is a claim about how many extra-credit points the feature receives.

### Cache-sized in-memory subruns

`SortPlan::setCacheRunsEnabled(false)` turns cache partitioning off for that plan only. The default is on. `Test.exe --cache-runs off` and an optional `cache-runs=off` token on the external driver do the same. Adaptive and cache-runs can be set together. Leaving either flag out keeps its default.

When a `sortRows` range does not already fit in `CACHE_SIZE`, the range is split into contiguous power-of-two blocks:

1. Each block is fully sorted with the same bottom-up merge (and adaptive boundary skips).
2. Merges then continue from that block width across the whole range.

The merge tree is the same as the original bottom-up sort. Independent merges run in a different order, so key comparison counts match cache-off for the same adaptive setting. Cache subruns stay in the pointer vector. They are not written as disk runs.

Logical workset of a k-row block:

```text
sum(Record::accountedBytes()) + 2 * k * sizeof(Record*)
```

A one-pass scan of the range collects the total record bytes and the maximum row. If the whole range already fits, it stays one segment. Otherwise the largest power of two that fits under the max-row bound is used; the last segment may be shorter. `CACHE_SIZE == 0`, or a row so large that two rows cannot fit, falls back to the original loop without rejecting input that still fits in `MEMORY_SIZE`. A few long rows can force that conservative fallback.

The full-range auxiliary array is still charged and allocated once. Cache windowing does not shrink that allocation and does not change admission. The workset bound is an estimate: it omits allocator headers and cache-line padding and does not prove hardware cache residency.

Whole-batch adaptive monotonic fast paths still bypass partitioning and keep the N-1 comparison counts. Cache merges remain run-generation comparisons, not external merge comparisons.

Subrun orderedness is checked only when compiled with `-DCS764_CACHE_VERIFY`. That observer uses a separate comparison counter and does not change sort results, memory accounting, or production comparison counts. Default builds leave `cache_verify_enabled=0` and `cache_verified_blocks=0`. `make test-cache-runs` rebuilds with alternate `CACHE_SIZE` values (override `-I` before the project root) and also builds one observer binary for the dedicated subrun check. `make bench-cache-runs` writes `bench/cache-runs/stats.csv` from the production (observer-off) build and records `cache_verify_enabled`. Acceptance is comparison-count equality and correctness, not wall-clock speedup. Plain measurement paths also track `Record::compareKeys` calls so unclassified compares cannot hide.

## Offset-value coding (OVC), final streaming merge only

OVC defaults **off**. `SortPlan::setOffsetValueCodingEnabled(bool)` is per plan
and copied at iterator construction. Enable with `Test.exe --ovc on` or the
external driver token `ovc=on`; `off` disables it. These compose with adaptive,
cache-runs and read-ahead. Duplicate, missing and unknown values fail before
plan execution. Test.cpp keeps intermediate plans in PlanOwner.

This implementation adds a separate bounded **loser tree**, not a renamed
winner tournament. OVC does not change in-memory sorting, run generation,
intermediate merges, reducers, other operators, or the version-1 run format.
Witness still checks complete row data independently. It consumes no OVC codes.

The design follows the common-reference rule and local-loser invariant in
[Graefe/Do, EDBT 2023, section 3](https://openproceedings.org/2023/conf/edbt/3-paper-42.pdf)
and the sorting background in
[Do/Graefe, sections 3.2–3.4](https://arxiv.org/pdf/2209.08420).
A code records the first difference from a preceding, smaller reference key.
When two codes share a reference, the later offset sorts first; at the same
offset, smaller values sort first. Matching codes require more key inspection.

Here a code is `(field slot:uint64, byte:uint64, value:uint16, completeEqual)`.
A valid leaf has a live row; exhausted leaves use index -1 and never undergo
key comparison. `completeEqual` explicitly distinguishes proven full equality
from a matching partial code. No pointer to an emitted/predecessor Record is
stored. Stable tie-breaks use existing input run order, then leaf index, outside
the string key; they do not alter DISTINCT/COUNT equality.

At each internal node, the stored row index is the **loser**, and its code is
relative to that node's local winner. On the global winner's path every stored
loser is therefore coded relative to that global winner. Replacement first
compares the same-run successor with the still-live old winner, creating a code
relative to it. Replay compares this carry code with the stored code at each
node, both relative to that old winner. Different offsets/values need no new
key access. For equal partial codes the known matching symbol is skipped and
comparison resumes at its next coordinate. The new loser is encoded relative
to the new local winner; for a code-only decision its old code is already the
correct loser code. The winning **old** code is carried to the next level, so
the common reference remains the predecessor throughout replay. The old row
is released only after replay; no lifetime extension or key copy is required.
Initialization builds local winners bottom-up and records each match's loser
and first-difference code using the full comparison core. It does not apply
loser-tree update rules to the existing winner tournament.

The virtual key view has no normalized-key allocation. Fixed records expose
unsigned byte+1 symbols followed by 0. TSV fields expose NULL as `[0]`, and
non-NULL as `[1, byte+1..., 0]`, in the supplied key-slot order (e.g. {2,0}).
Thus NULL precedes every string, a string prefix precedes its extension,
embedded NUL/high bytes keep unsigned byte order, and only equal whole fields
advance to the next field. The tag/end alphabet prevents boundary ambiguity.
Coordinates address the actual field and byte directly: skipping a known
prefix does not scan that prefix again. Payload columns are not included.
All coordinates are 64-bit, without packed shifts or 8/16-bit truncation.
Direct Record tests include empty strings (the TSV parser still rejects empty
cells), embedded NUL, high bytes, and differences past byte 65536.

Admission uses the actual simultaneous lifetimes. Let M be the maximum raw
record size and G the sum of `max(0, M-currentHeadBytes)` for disk heads.
Resident rows are already fully charged, so they contribute no such growth.
The additional reserve is G+M for PLAIN and G+3*M for DISTINCT: replacement
needs old hold plus replacement (2*M), whereas retainHold needs output, old
hold and new clone (3*M). These are separate instants, not an additive 5*M.
COUNT retains its checked replacement/key/output projection reserve plus G.

RunReader constructs each TSV string directly at its decoded length, matching
Scan/clone allocation rather than growing an empty string with resize. On this
libc++ a 28-byte string therefore retains capacity 31 instead of 47. The header,
wire bytes, byte counters, and common synchronous/read-ahead decoder are
unchanged. This makes the run-generation size bound safe for future decoded
heads and replacement records; round-trip tests cover allocation boundaries,
NULL masks, clone sizes, and cross-block payloads.

Memory is O(fan-in): `sizeof(OvcTree) + powerOfTwo(fan-in)*sizeof(Node)` with
one exact `new[]`, no vector growth or per-row metadata. On this arm64 build a
node is 32 bytes and the tree is 48 bytes (16 slots = 560 controlled bytes).
The virtual view object is included in OvcTree; fixed automatic position/code
locals use the native call stack, outside the operator-new contract.
All heap state is charged before either allocation; the current row handoff and
reducer reserve must still fit. The old tournament stays allocated/charged as
well. OVC off adds no Cursor/Record or SortExternal cost. Iterator settings,
pointers and historical counters live in the already-excluded iterator object;
all live OVC nodes/codes are in the charged heap state. No controlled metadata
or buffers are moved to malloc. Async read-ahead keeps its original page budget.
When OVC is requested the final manifest window is freed before arming the
trees; production off retains its original allocation overlap. Fan-in planning,
initial spill and intermediate rewrite choices are unchanged.

Fallback reasons are `disabled`, `in-memory`, `single-source`, `budget`, and
`representation` (checked size/reserve arithmetic), and `projection-reserve`
(repeated COUNT grouping columns whose copied heap multiplicity is not bounded
by one raw row; these keep the original sorter). Fixed-input COUNT also reserves
its existing TSV key/output projection bound. A state allocation failure,
I/O error or corruption is propagated, never converted to successful fallback.
State/build/replay exceptions with read-ahead active join workers during the
existing cleanup. Repeated next after failure remains failed. No OVC work runs
on the read-ahead worker.

`sort-stats-ovc` uses only `ovc_*` fields:

- requested/enabled/fallback and full_scan_control describe the chosen path.
- initial counts full key comparisons building nodes; successor counts the
  additional predecessor/successor comparisons. Both count as merge tuples.
- code_only counts comparisons decided without reading key symbols, including
  proven equality; offset_decisions/value_decisions distinguish the two common
  first-difference cases. continuation counts comparisons entering the key core.
- symbols counts every virtual symbol loaded on both sides, including tags and
  terminators; key_bytes counts each actual payload-byte load on both sides.
  Building codes, successor comparisons and extending collisions all contribute.
  No conversion scan or full normalized-key copy is omitted: there is none.
- equalities counts full equality outcomes (including repeated code decisions).
  empty counts matches involving exhausted/artificial leaves; these are not
  tuple comparisons. fields examined still feeds fieldComparisonCount.
- metadata_bytes/metadata_peak report the charged exact object plus array.
  work_measured=1 only for the instrumented OVC/control path. Production off
  and budget fallback use the existing compareKeys core; their byte work is
  **unknown**, not a claim of zero actual work.
- comparisons = initial + successor + continuation + code_only. tuple_total
  retains the sort's total comparison count; legacy_comparisons counts the
  existing compareRows path. tuple_total = legacy_comparisons + comparisons.

The fixed PLAIN driver's actual `Record::compareKeys` observation now checks
`key_compares + ovc_comparisons == run_comparisons + merge_comparisons + verify`.
The legacy off equation remains its special case. No compareKeys calls are
fabricated. Witness/reducer comparisons are outside the sort's tuple count.

For a fair symbol-work control use `ovc=on ovc-control=on` in the external
driver, or `setOffsetValueCodingFullScanControl(true)`. This uses the same
loser tree, sources and key core,
but forces every replay key comparison to start at coordinate zero. It omits
the extra predecessor/successor comparison because it does not need a carry
code: OVC alone pays that cost. Initialization comparisons are needed in both. It is a
measurement control, distinct from production `ovc=off` (memcmp/string compare,
whose internal byte inspections are not known). Source schedules and stable
outputs are checked against production off as well. Full-scan control is not a
new sort feature and is not the default OVC path.

```sh
make test-ovc
make bench-ovc
make test-read-ahead
make test-cache-runs
make test-adaptive
make test
make test-sanitizer
```

All temporary-sort suites run sequentially. The new suite covers exhaustive
small sorted-run combinations, full stable-row oracles, 16 switch combinations,
small budgets, code/equality/exhaustion cases, and failures before state
allocation, during build/replay, successor allocation and after output on run
read errors. Ordinary builds scan successive allocation failures and check
records, sort iterators, unpaired allocations, workers, descriptors and temporary
directories before exit. ASan replacement-new probes explicitly report NOT-RUN;
unsupported LSan is not a pass. Early deletion, repeated EOF/init and interleaved
iterators are included. Existing suites and official files are retained.

`bench/bench_ovc.py` writes only `bench/ovc/stats.csv`; it records base/dirty,
all settings, oracle, tuple/code/symbol work, sources, rewrites and both ledger
and independent allocation peaks. Two controlled long-prefix distributions
must save at least 30% of symbols **including** code building. Equal keys and
uniform short random ASCII keys are reported too, with multiple seeds.
That threshold is a workload-specific byte-work result, not a speed guarantee.
No wall-clock correctness criterion, hardware-cache or physical-I/O claim is
made. Final results and limitations are in `bench/ovc/report.txt`.

## Asynchronous read-ahead (optional, default off)

`SortPlan::setReadAheadEnabled(bool)` controls one plan. Each iterator copies
that setting at construction. Enable it with either CLI:

```sh
./Test.exe --count 100000 --size 8 --read-ahead on --adaptive on --cache-runs on
# external_driver is built by the Python test/benchmark helpers:
external_driver sort-fixed input.txt output.txt 100000 8 read-ahead=on adaptive=on cache-runs=on
make test-read-ahead
make bench-read-ahead
```

Use `--read-ahead off` / `read-ahead=off` to disable it. Unknown values, missing
values and duplicate tuning options fail. Test.cpp retains PlanOwner ownership
while setting all three flags. The three existing CLI plan-allocation failure
checks remain in the regression suite.

Only the **final streaming external merge** can enable read-ahead. It selects
the disk run with the largest row count, then checks that its remaining file
size is at least two effective blocks. Each SortIterator starts at most one
joinable POSIX worker. Other readers, intermediate merges and MergeJoin replay
remain synchronous. When that selected run ends, remaining readers stay
synchronous; there is no reassignment, multiple-worker scheduler or forecasting.
In-memory sorts start no worker. Neither fan-in planning nor spills change.

The worker executes offset-based `pread` into one lookahead block while the
consumer decodes its active block. It builds no Record, compares no keys, touches
no Witness or allocation-phase hook, and performs no controlled C++ heap
allocation. A TLS marker lets the plain driver's replacement operator new abort
before touching its single-threaded allocation registry if worker code ever
allocates. Only the main thread materializes rows; every Record owns its data.
The common readSome/readExact decoder handles lengths and payloads crossing
blocks, NULL, short reads, EINTR and real EOF. fstat is an eligibility hint;
actual reads still detect truncation, invalid fields and trailing bytes.

The reader's existing `new char[HDD_PAGE_SIZE]` pays for the complete context
and both blocks. Let P be that reader buffer budget, A = alignof(max_align_t),
and S = sizeof(ReadAheadContext):

```
C = ceil(S / A) * A
B = floor((P - C) / (2 * A)) * A   when P > C; otherwise B = 0
[C bytes: live control object and alignment][B active][B lookahead][< 2*A slack]
C + 2*B <= P
```

B is the **effective raw I/O block size**, not HDD_PAGE_SIZE. B < 128 falls back
to the original synchronous reader. On this arm64 macOS build, A=8 and C=320
(production), so page128 falls back, page800 uses B=240, page1024 B=352,
page4096 B=1888, and the default page500000 B=249840. Test-only hooks add eight
control bytes (C=328); tests compute their layout from the compiled types.
`sizeof(RunReader)` is 56 before and after this change. Its actual controlled
allocation remains 56+P bytes for both paths; synchronous readers gain no fixed
heap cost. New iterator statistics occupy the iterator object, which has always
been outside the working-set contract. Live asynchronous metadata is in P.

Initialization first validates the unchanged version-1 run header. It owns a
duplicated descriptor and closes FILE, detaching stdio's buffer, **before**
placement-constructing the context in that buffer. It establishes ownership and starts the worker in its condition-variable wait,
fills the initial active block on the main thread, then queues one lookahead
request. A failed thread start performs no pread. Thread creation failure destroys the context and rebuilds
the original buffered FILE at the logical read offset; a bad file, read error,
or bad_alloc is not treated as fallback. pthread initialization errors propagate.

A mutex and condition variable publish completed buffers and serialize ownership
handoff. No active block is overwritten and consumers wait only at an exhausted
block whose replacement is still pending. Worker errors retain errno and become
PlanError on the main thread; exceptions never cross the thread entry point.
Reader and sort failures are terminal, including repeated next(). Normal EOF,
errors and early destruction stop new requests, wake the worker, join it, close
its descriptor, then destroy synchronization objects and free the page. Sort
cleanup deletes its temporary files after readers are gone. Destructors do not
throw. Test barriers have an explicit stop callback and a ten-second timeout.

The independent `sort-stats-read-ahead` line uses only `ra_*` fields:

- requested/enabled and fallback (`disabled`, `no-disk-run`, `buffer-small`,
  `short-file`, `thread-start`, or `none`);
- workers_started/ended and max_alive; requests queued versus reads (actual
  background syscall attempts, including short reads, EINTR and EOF), plus
  off_thread_reads;
- used_blocks/used_bytes delivered from worker-filled blocks, waits (block
  handoffs that required waiting), and discarded_bytes fetched by the worker
  but never delivered to the decoder;
- raw_pread_bytes (initial main-thread fill plus background bytes), block_bytes,
  control_bytes, reader_buffer_bytes (configured P per reader),
  controlled_alloc_bytes (the enabled reader's full 56+P allocation, zero
  when no asynchronous reader is enabled), and
  peak_accounted (the whole sort ledger peak).

Counters are saved after join and before context destruction. Existing
read_bytes still counts bytes delivered to the run decoder plus the existing
manifest reads; stdio read-ahead never counted its hidden buffer fills either.
The new raw_pread_bytes is separate and is **not added** to read_bytes. Neither
counter measures physical disk traffic, OS cache misses or device transfers.

MEMORY_SIZE remains the controlled operator-new working set of one Sort, not
RSS. It includes reader objects/pages and all controlled buffers/metadata. Native
thread stacks, pthread/libc internal storage, allocator headers, OS page cache,
and the already-excluded iterator object are outside that contract. No
controlled buffer moves to malloc, and charges are released only after the
allocation is gone. Plain tests measure independent C++ allocation peaks;
ASan replaces that probe and explicitly reports it and operator-new injection
as NOT-RUN, not passed. LeakSanitizer support is reported separately.

`tests/test_read_ahead.py` compares full rows against independent Python oracles
for on/off crossed with adaptive/cache settings, including stable equal keys,
TSV/NULL/composite keys, long fields, DISTINCT and COUNT. It compares schedules
and comparison counts, checks page128/page800 budgets, and requires real worker
starts, off-thread reads, requests and consumed data. Its compiled-only probe
blocks a worker read and demonstrates correct output using the same reader's
still-active block before releasing the barrier. It checks repeated EOF/init,
interleaved iterators, malformed runs, forced start/read/init/Record failures,
and early deletion with pending I/O. Records, sort iterators, C++ allocations,
descriptors, workers and temporary sort directories are checked before exit.
The probe's two-field TSV run deliberately splits a four-byte length across a
block and spans several blocks with a payload. Production benchmarks compile
without CS764_READ_AHEAD_TEST and without the cache verification observer.

The new benchmark writes only `bench/read-ahead/stats.csv`. Paired runs use the
same input, seed, budget and other switches, covering memory-only, small-page
fallback, an enabled single-round stream and enabled multiple rounds. It records
logical counters, budgets and independent allocation tracking. Scheduling can
change wait counts; no timing, speedup, physical I/O or hardware-cache claim is
made. Acceptance results and platform limits are in
`bench/read-ahead/report.txt`.

All repository entry points and independent Python builders use `-pthread`.
The official Makefile and SHA256SUMS remain unchanged. To build an external
copy of the official package from its own directory, supply both compilation and link flags (add the
SDK C++ include path only if your compiler needs it):

```sh
make test ENGINE=/absolute/path/to/CS764-project \
  ENGINE_FLAGS='-std=c++11 -pthread' ENGINE_LIBS='-pthread'
```

## External merge

Input that fits in the budget stays in memory and creates no run file, including a TSV table whose later rows are longer than the earlier ones. The next row's own size is what decides. Each spilled batch is a sorted run of the rows that filled it, under `/tmp/cs764-exsort-<pid>-XXXXXX/`, created with `mkdtemp` for that iterator only. The directory is removed on success, on an early `delete`, and when `init` or `next` throws. Cleanup reads that directory and unlinks the names it finds, then removes the directory. It does not keep a list of deleted runs, and it does not touch any other directory.

Run names, input order, and row counts are appended to `manifest.bin` in that directory. A merge pass reads a window of at most fan-in entries, writes the survivors to a new manifest, and deletes the runs it consumed. The number of runs can grow with the input. The resident metadata cannot: it stays within one fan-in window, and fan-in is the number of open runs whose buffers, records, and that window fit in the budget. One extra record is reserved because the record being emitted stays allocated until its replacement has been read.

Runs are contiguous slices of the input, in input order. The in-memory sort is stable, so equal keys inside a run stay in input order. A later merge prefers the earlier run when the keys compare equal, because every record in an earlier run precedes every record in a later run. An intermediate run keeps the earliest order of the runs it merged. The same `compareKeys` rule is used for batch sorts and for merges. The run order is not an extra key comparison.

`HDD_PAGE_SIZE` is `HDD_LATENCY * HDD_BANDWIDTH`, about 500 KB. That is the transfer that takes as long as one seek. Each open run has one buffer of that size. Fan-in is however many of those buffers, plus one record, a cursor, a heap slot, and a manifest entry, fit beside the output writer and one extra record for the handoff. When more runs exist than that, they are merged in groups. A **merge round** is one pass that merges at least one group of two or more runs. The last round streams through `next()` and does not load the merged result back into a vector. Reading a single run is not a round.

The run file starts with the magic `CS764RUN`, a version, the record kind, the fixed width, the column count, and the row count. Each fixed record is exactly its bytes. Each TSV column is a NULL tag or a length plus its bytes. A short read, a bad magic, or a trailing extra byte throws `truncated run` or `corrupt run`. A short fixed-length *input* file can still end early; a damaged run cannot.

`write_bytes` counts bytes passed to `fwrite`; `read_bytes` counts bytes delivered by run/manifest readers. They are not physical disk transfers. The default is this single HDD path; optional logical SSD/HDD placement is described below. Optional asynchronous read-ahead is described above.

## Comparison statistics

Statistics belong to one `SortIterator`. There is no process-wide comparison counter.

| Field | Meaning |
| --- | --- |
| `input` | Records pulled from the child iterator. |
| `output` | Records in the sorted result. Duplicates are kept, so this equals `input`. |
| `produced` | How many of those `next()` had returned when the iterator was destroyed. |
| `comparisons` | Run-generation comparisons plus merge comparisons. Witness checks are not included. |
| `runs` | Sorted runs written before any merge. Zero when nothing spilled. |
| `merge_rounds` | Passes that merged two or more runs, including a final streamed merge. |
| `fan_in` | The most runs opened together. `fan_in_limit` is what the budget allowed. |
| `write_bytes`, `read_bytes` | Bytes this sort wrote and read. Not physical disk I/O. |
| `peak_accounted` | High-water mark of this iterator's accounted working memory. |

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

`SortPlan(input, keys, mode, counted)` sorts in memory with the same bottom-up merge sort. `PLAIN` keeps duplicate rows. `DISTINCT` removes duplicate rows after the rows are in order, including duplicates that came from different runs or different merge groups. It does not rewrite run files, and it does not drop duplicates during an intermediate merge. `COUNT` groups on `keys`, which may be a subset of the columns, and emits one TSV row per group: the grouping columns in the order given, then a decimal count. `COUNT(*)` (`counted == ALL_ROWS`) counts every row. `COUNT(column)` counts that input column only when it is not NULL, and a group whose values are all NULL is still emitted with count 0. An empty input with a non-empty key list emits nothing. An empty key list throws `COUNT requires a grouping key`. `columnCount()` is `keys.size() + 1`. A witness or a later sort uses output positions `{0, 1, ...}`, not the input indexes. `COUNT_DISTINCT` still throws `PlanError`. `keys` is most-significant column first: `{0}` or `{2, 1}`. The whole `Record` moves during the sort, so columns that are not keys stay with the row until the final aggregation. Equal keys keep their earlier order.

`DISTINCT` compares the whole row. The key list has to name every column exactly once; a list that skips a column throws `DISTINCT requires every column as a key` and does not keep one arbitrary copy of the unnamed fields. A negative key, or a key past the header width, throws `invalid sort key`, including on an empty table whose width is known. NULL equals NULL. NULL does not equal any string. `"01"` and `"1"` stay different. The output has the same columns, in the same order. An empty table, a single row, and a header-only TSV are ordinary inputs.

The final DISTINCT output keeps one clone of the previous row so the next row can be compared with it. COUNT keeps the current group's projected key, charged the same way, and builds the aggregate row from it when the group ends. That output row is owned by a guard as soon as it exists. The previous key is released before the next group's key is allocated, so the two keys are not live together. Both are released at the end of the output or when the iterator is destroyed. A row that `next()` has pulled and not yet returned is owned by a guard, including when the summary or `clone()` throws. `distinct_comparisons` and `group_comparisons` count those equality checks. They are not included in `comparisons`. `input` is the number of rows that were sorted. `output` is the number of rows returned after duplicate removal, or the number of groups. `log2(N!)` still uses the sort input `N`. A count that would pass 2^64-1 throws `count overflow`.

NULL sorts before every non-NULL string, in every key column. Non-NULL values compare as raw strings (`memcmp` of the common prefix, then the shorter string). They are not compared as numbers. This is the same rule for every column.

`comparisonCount` counts one comparison per key tuple, including a fixed-length whole-record comparison. `fieldComparisonCount` counts how many columns those tuples actually examined. A tuple stops at the first differing column. Witness checks call `Record::compareKeys` and are not added to either counter. The stderr line `sort-stats-fields field_comparisons=` reports the column count. The existing `comparisons=` field remains the tuple count.

```bash
./Test.exe --tsv --input queries/data/students.tsv --keys 2,1 --output sorted.tsv
```

## Witness

`WitnessPlan(input)` passes every row through unchanged. When its child is a `SortPlan` or an `InStreamPlan`, that execution checks the operator and publishes a summary of the rows it actually emitted. A sort above it reads that summary, so one witness can sit between two operators:

```text
Witness(Sort(Witness(Sort(Witness(Scan), keys, DISTINCT)), keys))
```

For `PLAIN`, the check is unchanged: the output multiset matches the input witness, and adjacent rows are in order. `DISTINCT` has two checks. The ordered stream, including rows that are about to be dropped, must still match the input multiset. Separately, every ordered row is fingerprinted before the reducer decides to keep or drop it. A row enters the expected unique summary when that fingerprint differs from the previous ordered row. The reducer is not consulted, so a test hook that keeps only one row per first column does not change the expected summary. The witness then rejects the smaller output. The expected summary is not a copy of the output fingerprint. The output witness also rejects an out-of-order row and a repeated row. An `InStreamPlan` above a sort uses the same two summaries. `COUNT` checks the raw ordered multiset the same way, then compares the emitted groups with an observer that seals each group from that stream. The observer keeps one projection fingerprint, one output-prefix hash, and one counter. It does not read the reducer's count or the emitted row. The output witness rejects a repeated group even when the counts differ. A fault that merges on only the first key, counts NULLs, changes 2 and 4 into 3 and 3, drops a zero count, drops the last group, edits a key, repeats a group, or swaps two groups fails that check and does not set `sortVerified()`.

```text
Witness(Sort(Witness(Sort(Witness(Scan), {0})), {1}))
```

The summary is a row count and two 64-bit fingerprint sums. It does not keep the rows, and hashing a row does not allocate a string of the encoded bytes. Each byte of that encoding is folded as it is produced. Each `init()` builds a new summary inside that iterator. The sort copies the input witness's summary when it finishes draining that iterator, and the output witness reads the copy stored on that same sort iterator. A second `init()`, or a second iterator on the same plan, does not add to the first summary. The fingerprint encodes the whole record: a tag for fixed-length versus TSV, the column count, and for each column a NULL tag or the length plus the bytes. NULL, column boundaries, and string length are all inside that encoding. An exception while `next()` still owns a row marks the summary failed and leaves it incomplete, so it is not a verified result.

The check runs when `next()` receives end of input. It does not wait for `commit()`, and the destructor does not throw. If the inner check throws, that summary stays incomplete, so the outer sort does not treat it as a finished correct input. `WitnessIterator::sortVerified()` is that iterator's own result. `WitnessPlan::sortVerified()` is only the newest iterator: `init()` clears it, and an older iterator finishing does not set it again.

`SortPlan`, `WitnessPlan`, and `WritePlan` pass `columnCount()` through. A key is checked against that width when the sort is constructed, including an empty table or a single row that never compares.

- Adjacent output rows are in order on the sort keys. This walk is not a second sort of the input. `DISTINCT` also rejects two adjacent equal rows.
- For `PLAIN`, the output row count and the two fingerprint sums match the input witness. A lost row, an extra row, a changed field, or a changed duplicate count changes the count or a sum.
- For `DISTINCT`, the pre-dedup ordered stream matches that input witness, and the output matches the unique summary computed from the pre-dedup stream.

The sums are 64-bit wrapping additions of two independent hashes. Different multisets can still collide. This is not a mathematical proof of equal contents. `tests/test_tsv_sort.py` compares the full rows with a Python `Counter`. `tests/test_distinct.py` compares DISTINCT output with a Python sort of the full rows followed by adjacent unique rows. `tests/test_count.py` groups by the full key tuple and compares every group's key and count. The negative iterator tests ask `SortPlan::setDefect` to disorder the sorted rows, drop the last row, or change a non-key field, and require `WitnessPlan` to throw `rows out of order`, `row count changed`, or `row contents changed` without setting `sortVerified()`. DISTINCT defects omit a unique row, emit a row twice, change a field, or swap the first two unique rows. Those throw `distinct row count changed`, `duplicate row`, `distinct contents changed`, or `rows out of order`, and they do not set `sortVerified()`. The same four failures are checked on `InStreamPlan`. A separate hook keeps only the first row of each first-column value. Sort and InStream both refuse to verify that output, because the expected unique summary still saw every full row.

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

`tests/test_external_sort.py` recompiles the engine against replacement `MEMORY_SIZE` and `HDD_PAGE_SIZE` values. It checks a sort that does not spill, one merge round, and fixed inputs that must succeed as they grow: 80, 300, 500, 1000, and 5000 records at 4096/128, and 100, 140, and 200 records at 4096/800. The 200-record case has to take more than one merge round. It also checks an empty input, a single row, a short last run, equal keys in different runs, NULL rows, long strings, a compound key, the same 80 records with no spill in the default budget and a real spill in the small budget, a repeated and interleaved plan, early deletion, a truncated or corrupt run, a run-write failure, and a record or merge set that does not fit. The same TSV rows are sorted with a long field of 300 and of 600 characters at the start, the middle, and the end, after 25, 28, 29, 30, 31, or 35 short rows. A row is kept in memory when it fits and spilled in a multi-row run when the batch does not. A single field of 5000 characters has to fail with the single-record error and remove its temporaries. Eight-row sorts in the shape of the official t02 and t03 queries stay in memory. Twenty short rows plus one 1000-character field stay in memory at 4096/128, with the long row at the start, the middle, or the end. At 4096/800, 27 to 32 short rows stay in memory and 33 or 80 spill. Thirty-two short rows plus one field of 23, 31, 47, 63, 71, 72, 79, or 80 characters, placed at the start, middle, or end, spill and finish inside the budget. A larger TSV forms initial runs that hold more than one row, including one merge round and more than one round. The same TSV rows match under the default budget, which does not spill, and under 4096/128, which does. The oracle is a stable Python sort of the full rows.

The driver counts `operator new` / `new[]` requested bytes while the sort runs. `SortIterator` and `ScanIterator` tag their own objects at allocation, and those objects stay out of the working set for their whole lifetime. The measured peak is the high-water mark of every other live request. It does not subtract `sizeof(ScanIterator)` after the fact: that iterator is already destroyed during the output phase, and a fixed subtraction there would hide bytes that are still live. That measured peak and the engine's ledger both have to stay within the budget, and the ledger cannot sit more than a small slack below the measurement. The same counter covers the variable-length cases. A peek does not adopt. Scan may hold only the next row, and only inside the room the sort offered; the line buffer is freed before the peek returns and is not part of the sort's peak. `next()` adopts the record it hands over, including a record the sort has not committed yet. That measurement sorts the scan directly, so a witness's saved rows are not mixed into the peak. AddressSanitizer replaces `operator new`, so the sanitized run reports the counter as off and checks the ledger only. `FILE` buffers from `malloc` are in neither number.

## InStream DISTINCT

`InStreamPlan(input, keys, DISTINCT)` reads an input that is already sorted on `keys` and removes adjacent duplicate rows. It does not sort. `PLAIN` is not accepted. `COUNT_DISTINCT` throws `PlanError`. `COUNT` uses the same output schema as sort `COUNT` and does not re-sort. The key rule for `DISTINCT` is unchanged: every column is required. `COUNT` accepts a partial key.

DISTINCT keeps one clone of the last row the reducer compared. COUNT keeps one projected key and one counter. A large group only increments the counter; the rows are deleted as they are consumed. When the group changes, the output row is guarded before the next key is allocated, and the previous key is released first. The first `next()` reads through the end of the first group and one lookahead row when another group follows, then drops that lookahead after projecting its key. Initialization does not read the input. Both clones are replaced when the group changes and freed at EOF, on destruction, and when `next()` throws. A row obtained from the child and not yet returned is owned by a guard, so a `bad_alloc` from the summary or from `clone()` deletes it. A repeat defect may hold one extra row for the next `next()`. The number of retained rows does not grow with the input or with the number of groups. This state is not part of a `SortIterator`'s `MEMORY_SIZE` ledger. The expected summary is a fixed-size observer of the raw stream, updated before the reducer classifies the row. `peekNext` returns `Unknown` until an output row is already waiting, and it does not forward the child's row size. An input row that compares greater than the previous row throws `InStream input is not sorted`. Those comparisons are `InStreamIterator::comparisonCount` or `groupComparisonCount` and are not sort comparisons or witness comparisons. After the last group, another `next()` returns NULL and further calls stay NULL.

## Inner merge join

`MergeJoinPlan(left, right, leftKeys, rightKeys, INNER)` joins two inputs that are already ordered on their own keys. It does not sort. A missing key, two key lists of different lengths, a negative index, or an index past a known schema is `PlanError`, including when the table is empty and the header still gives the width. An unknown schema (`columnCount() == -1`) is checked when a row arrives. `columnCount()` is the sum of the two widths when both are known, and `-1` when either is unknown. Fixed-length records are rejected with `MergeJoin supports TSV records only`. The set-operation constructor still throws `PlanError`. Outer joins are described below, and semi/anti joins after that.

NULL still sorts first, and two NULL columns compare equal, but a NULL in any join-key column does not match. Comparison is the existing string order, so `"01"` and `"1"` are different. The output row is every left column followed by every right column, and both copies of the key are kept. A non-key NULL is copied through. If a key has `m` left rows and `n` right rows, the output has `m * n` rows. Within one key the left row changes slowest: each left row is paired with the right rows in the order those right rows were read.

`next()` yields one pair. The right-hand rows of the current key may be kept and replayed; the inputs and the full cartesian product are not stored. `init()` opens the children and does not read them. The record from `next()` belongs to the caller. A right-hand `init()` failure deletes the left iterator. A child exception, an output allocation failure, or `delete` before EOF frees the rows and spill files the join still holds. After a normal EOF both inputs have been read to the end, so their witnesses finish and an unsorted tail is still reported. Another `next()` returns NULL. Two iterators of one plan do not share a group or a witness epoch.

Each side's full key tuple must be non-decreasing. A descent throws `join input is not sorted`. Those comparisons are not sort comparisons and are not added to a `SortIterator` comparison count.

`MEMORY_SIZE` is the accounted `operator new` / `new[]` working set of one `MergeJoinIterator`, not the pipeline and not RSS. It includes rows taken from a child, the lookahead, the group pointer buffer's real capacity (and both the old and new buffers while that buffer grows), a spill reader or writer with its page, the temporary directory path's heap block, and one full output row while that row is built on top of the rows the join still holds. A row is not dropped from the ledger while the join still holds it. A TSV scan may measure the next right-hand row with `peekNext(0)` before that row is charged; the line buffer is freed before the peek returns, and the row is charged only when `next()` hands it over. The join object itself is not part of the working set. Before another right-hand row stays in memory, the join reserves the retained left row, the group, the pointer growth, the lookahead, and that output row. It also reserves a spill writer and the directory string. Assigning the path onto an empty string grows to `max(length, 2 * capacity())` and then uses the recommended heap; the reservation uses that size, and the ledger charges the capacity actually stored after the assignment. If keeping the row would not leave room for the output, the group is spilled while the writer still fits. Each later left row is checked again before it is accepted: the old and new left rows overlap the retained group, the reader, and the lookahead, and the output is sized from the new left row rather than from the first one. If that set does not fit, the group is spilled before the new left row is read. A source that answers `Unknown`, or `NeedRoom` even after a second peek with the free budget, is not treated as unsupported and the check is not skipped. Before that row is read, a finished replay reader is released, and a resident group is spilled when the spill writer still fits beside it. The next row is then charged on that smaller set. The join rejects the row only when that charge, or the replay that must sit beside the row, does not fit. Rows the join still holds stay on the ledger, and the spill directory is removed on success and on the exception path. The error when neither choice fits is `join working set does not fit in MEMORY_SIZE`.

A right-hand group that would not leave room for that overlap is written to `/tmp/cs764-join-<pid>-XXXXXX/group-N.run` and replayed once per matching left row. The run stores every column, including NULL. The record a replay reader returns is owned by a guard from the moment it is charged, so a throw from building the output row, from a fingerprint, or from `clone()` deletes it and uncharges the ledger. The directory is removed on success, on an early `delete`, and when `init` or `next` throws, including `bad_alloc` while the directory path is stored and an I/O error while the run is written or read.

The witness wrapped around the join does not treat EOF as success and does not reuse the sort's multiset check. The expected summary is sealed from every input row as it is read, before the reducer matches, skips, or loads a group, using the full key tuple. It does not follow pairs the reducer walked, kept, or emitted, and it does not wait for `loadGroup` to start. Finished keys are a constant-size summary; a second finished key on one side is the only observer buffer, and that buffer is charged. A non-NULL full key with `m` left rows and `n` right rows adds `m * n` and the product of the two groups' fingerprint sums. For INNER, a NULL key adds nothing. A second full key inside one reducer group is sealed on its own, so matching only the first key does not make the wide product look complete. The output witness splits each result at the left schema, hashes the two sides, and adds the same per-pair product. Each side hash mixes `L` or `R` before the TSV bytes, so an equal-width swap of the two halves is a different product. Multiplying an untagged hash by a constant would not do that, because multiplication is commutative. `fingerprint()` itself is unchanged, and sort, `DISTINCT`, and `COUNT` still use it. Both hashes are 64-bit, so two different pairings can still collide; the sums are not a proof. Comparing the two sides' marginal hashes would miss a swapped pairing, and this check does not do that. `verified` is set only after EOF when the count and both products match. An early stop, a failed `init`, or an exception leaves it false, and a failed witness stays failed. The check is per iterator and per `init` epoch. It does not increment the sort's comparison count. A fault hook (`cs764_join_fault`) changes only the reducer: drop a pair, emit one twice, change a payload, match a NULL key, match on the first key only, swap the first two pairs, skip a whole matching group, drop one row while the group is loaded, or skip a matching group before it is loaded. Outer-only faults drop or duplicate an unmatched row, turn one NULL pad into an empty string, shorten the pad, swap the two sides of the output, or drop the unmatched tail. The Python tests also compare every output row with `collections.Counter`.

## Outer merge joins

`LEFT_OUTER`, `RIGHT_OUTER`, and `FULL_OUTER` use the same constructor and the same input order as `INNER`. The output is still every original left column followed by every original right column. `columnCount()` stays the sum of the two widths when both schemas are known. A NULL in any key column does not match, so two rows whose keys are NULL are unmatched on both sides; they are not a cartesian product. Non-key NULLs are copied. NULL padding is the column value `\N`, not an empty string. Duplicate unmatched rows are kept one for one.

Matched keys keep the INNER order: within one non-NULL key the left row changes slowest, and the right rows stay in input order. An unmatched left row is emitted when its key is passed (`LEFT_OUTER` and `FULL_OUTER`). An unmatched right row is emitted when its key is passed (`RIGHT_OUTER` and `FULL_OUTER`). Equal NULL keys are not a group: each left NULL row is passed first, then each right NULL row. After one input ends, the other input's remaining rows are the tail and are emitted under the same rule. `INNER` still drops every unmatched row, including NULL keys, and does not build the `m * n` pairs those keys cannot produce. `python3 tests/test_outer_join.py` checks the multiset with `collections.Counter`; it does not use a set.

The same streaming observer seals the expectation from the raw inputs, not from the rows the reducer emitted. A non-NULL key that meets on both sides still adds `m * n` and the product of the two group fingerprint sums. A NULL key, and a non-NULL key the other side never meets, adds one output per preserved row: the row hash times the hash of an all-NULL row of the other side's width. Both hashes use the side tag (`L` for an original left row or a left-hand pad, `R` for an original right row or a right-hand pad) mixed in before `T`, the column count, and one `N` per NULL column. The NULL row is not stored. The same tag is what the output witness mixes into that half, so padding the wrong side fails even when both sides have the same width. The width comes from `columnCount()` or from a row that arrived. If the missing side is empty and its schema is unknown, the join throws `join schema is unknown` instead of guessing. `verified` is still set only after EOF, per iterator and per `init` epoch, and a failed check stays failed.

Padding is written straight into the output field buffer. The join charges that row, including the NULL columns' field objects, while it still holds the input row. The next input row is not read until a later `next()`. This input stays charged until that read, so the order check and the raw-input observer still see it, and the allocation counter still includes it. The padded output has already been returned by then; its ledger charge is released only once the caller owns it. A throw while this `next()` still owns the new output, including the unmatched-duplicate fault's `clone()`, deletes and uncharges that output. Reading the following row in the same `next()` would keep the old input, the output, and the next input alive together. Spill, the later-left size check, and the `Unknown` / `NeedRoom` preparation are unchanged. A NULL-key run does not allocate a right-hand group.

```
make test-regression  # includes tests/test_outer_join.py
```

The small-budget cases recompile with `MEMORY_SIZE` 4096 and `HDD_PAGE_SIZE` 128. `make test` and `make test-sanitizer` run this file after the inner-join tests. Official `t10`, `t11`, and `t12` are the left, right, and full outer joins on `students.tsv` and `enrollment.tsv`.

## Semi and anti merge joins

`LEFT_SEMI`, `RIGHT_SEMI`, `LEFT_ANTI`, and `RIGHT_ANTI` use the same constructor and the same sorted inputs. A row matches only when every key column is non-NULL and the full key is equal. A NULL key does not match another NULL key, so a preserved NULL key is absent from SEMI and present in ANTI. A NULL on the other side does not remove any other preserved row. Non-key NULLs and the rest of the payload are copied. `"01"` and `"1"` stay different. Duplicate preserved rows are kept one for one. Duplicate rows on the other side do not multiply the output.

The output is only the preserved side's original columns, in that side's input order. There is no concatenation and no NULL padding. `columnCount()` is the left width for the two left variants and the right width for the two right variants, including an empty table whose header already gives the width. An unknown width stays `-1`. Empty keys, unequal key counts, and a negative or out-of-range index are rejected the same way as `INNER`. Both inputs are checked for sort order. After one side ends, reading through EOF still reads the other side so its witness, order check, and summary finish. Stopping early leaves `verified` false. A later `next()` at EOF stays NULL. A second `init()`, and two interleaved iterators, keep separate summaries. A failed summary stays failed.

SEMI and ANTI do not build the `m * n` pairs and do not keep a duplicate group. The iterator holds the current row of each side. The first preserved row of a match is emitted when that one matching row has been seen. A caller that stops there has not read the rest of the duplicate group, and the join creates no spill for it. The inner and outer group-spill path is unchanged.

The output witness does not split a semi/anti row into two sides. `joinOutputSide()` is 1 for a left variant and 2 for a right variant. Each output row is hashed with that side's `L` or `R` tag. The expected summary is still sealed from the raw inputs: a non-NULL key that occurs on both sides contributes each left row once for `LEFT_SEMI`, each right row once for `RIGHT_SEMI`, and nothing for either ANTI. An unmatched preserved group, including a NULL key, contributes each of its rows once for the matching ANTI and nothing for SEMI. The summary is a count and two fingerprint sums. It is not built from the rows the reducer kept, and it does not store the cartesian product. `verified` is set only after EOF when the count and both sums match. Reducer faults that amplify by the other side, emit one row per key, swap SEMI with ANTI, drop, duplicate, or edit a payload, emit the other side, compare only the first key, match a NULL key, skip a group, or drop the unmatched tail are rejected. Sort, `DISTINCT`, and `COUNT` still use the untagged `fingerprint()`.

The working set is the same per-operator `MEMORY_SIZE` ledger. Held input rows, a key still needed for the next order check, and an output row not yet returned are charged. The next input row is not read until a later `next()`, after the caller has the output. Unknown and `NeedRoom` inputs are accepted. A throw from `init`, `next`, or an output allocation deletes the rows the join still owns.

```
make test-regression  # includes tests/test_semi_anti_join.py
```

`make test` and `make test-sanitizer` run that file after the outer-join tests. Official `t13` is `LEFT_SEMI` and `t14` is `LEFT_ANTI` on `students.tsv` and `enrollment.tsv`. `RIGHT_SEMI` and `RIGHT_ANTI` are covered by `tests/test_semi_anti_join.py`.

## Set operations

`UNION`, `INTERSECT`, and `DIFFERENCE` use `MergeJoinPlan(Plan *left, Plan *right, SetType type)`. `SetType` and `JoinType` use the same numeric values, so every schema, output, and witness decision checks `_setOperation` before it looks at the kind. `UNION` is not treated as `LEFT_OUTER`. The eight joins are unchanged.

Equality is the whole row. Every column must match. NULL equals NULL. A non-NULL value uses the existing string comparison, so `"01"` and `"1"` are different, and two rows that share only the first column are different. Each operation is a DISTINCT set:

- `UNION` emits a full row that appears on either side, once.
- `INTERSECT` emits a full row that appears on both sides, once.
- `DIFFERENCE` emits a full row that appears on the left and not on the right, once.

One hundred copies on the left and one copy on the right produce one `UNION` row, one `INTERSECT` row, and no `DIFFERENCE` row. One hundred copies on the left alone produce one `UNION` row and one `DIFFERENCE` row. The output is the original columns in ascending order, NULL first. It is not concatenated, padded, or counted. `Write` does not add a header.

Both inputs must have the same number of columns. A known mismatch is rejected when the plan is built, including two empty tables. `columnCount()` returns that shared width when both sides are known and equal. If only one side is known, that width is the shared constraint. If both are unknown, it stays `-1` until a row arrives, and an empty unknown input is not given a guessed width. Every row that is read must match the shared width. A fixed-length record is rejected with `MergeJoin supports TSV records only`.

The inputs are already sorted on every column. The set operator does not sort them again. A descent in a later column, including a tail after the other side has ended, throws `set input is not sorted`. A full consume reads both sides through EOF, so an `INTERSECT` or `DIFFERENCE` that can produce no further row still finishes the other side's order check and input witness. Stopping early leaves `verified` false.

The merge keeps the current row of each side, the comparison state, and a fixed summary. It does not build a join product, and it does not store a duplicate group or a set of distinct rows. A large run of identical rows does not grow the resident memory. `UNION` and `INTERSECT` return the first output row before the rest of that run is read. Equality and duplicate removal use `Record::compare` on the full row. A fingerprint is not treated as proof that two rows are equal.

The set witness is separate from the paired-join summary and from the SEMI and ANTI summaries. It checks full-row order, rejects a duplicate output row, and checks that the output count and the two full-row fingerprint sums match the expected set. The expected summary is written only by a set observer. `readSide` and end-of-input call that observer before the reducer classifies, skips, deduplicates, or emits the row. The observer keeps one fingerprint, a presence bit, and a few flags for the current group on each side. It does not read `_setPresence`, `_setSealed`, `_setEmitted`, the reducer's output, or a fault flag. The reducer still compares full rows to decide what to emit, and it does not add to the summary. For each distinct full row the observer records whether the left side, the right side, or both sides contained it: either side for `UNION`, both sides for `INTERSECT`, and the left side only for `DIFFERENCE`. NULL follows the set rule, so NULL equals NULL. Group identity uses `Record::compare`, not a fingerprint. The observer keeps a confirmed less, equal, or greater result only after that comparison. No opposite group is a different state from an opposite group whose record is already gone, and neither state is treated as equal or as a direction. If an ended group cannot be ordered safely, verification is refused. The stored hash is one representative `fingerprint()`, with no `L` or `R` tag, so the same row is the same element whichever side emits it. The eight joins still hash with their side tags. Sort, `DISTINCT`, and `COUNT` are unchanged. `verified` is set only after both inputs reach EOF and every check succeeds. A failed summary stays failed. A row that `readSide` has charged but not returned is released if the observer throws.

The working set is the same per-operator `MEMORY_SIZE` ledger and the same allocation-identity counter. Held input rows, the previous row used for the order check, pointer capacity, scratch, and an output row that `next()` has not returned are charged. The next input row is not read in the `next()` that returns an output row. Unknown and `NeedRoom` inputs are accepted. A throw from a child `init` or `next`, from an output allocation, or from verification deletes the rows and iterators the operator still owns. Set comparisons do not increment the sort's comparison counters.

```
make test-regression  # includes tests/test_set_operations.py
```

`make test` and `make test-sanitizer` run that file after the semi and anti tests. Official `t15`, `t16`, and `t17` are `UNION`, `INTERSECT`, and `DIFFERENCE`. One-operator `COUNT_DISTINCT`, sort tuning, and fixed-length set input are not implemented. `Filter` is the next section. Query plans 1–6 are in the query section below.

The alloc counter used by `join-tsv-alloc` follows each block by pointer. A record `next()` returns to the join is moved into the join's set, including a record the sort allocated in its own set and then handed over. A scan line freed before `next()` returns stays out of the join's set. Allocations the join makes itself, including the output row and the group buffer, stay in the peak. The counter does not drop every phase-0 block, and it does not subtract a fixed `sizeof` from the peak. The join object (phase 5), a scan or sort object (phase 4), and a witness clone (phase 3) are still outside the set. AddressSanitizer replaces `operator new`, so a sanitized run reports the counter as off and checks the ledger only.

## Filter

`FilterPlan(input, column, op, value)` keeps every input row whose column matches, in the input order. A kept row is that same record: every field and the payload stay as they were, and duplicate rows stay duplicated. It does not sort.

The nine operators are `EQ`, `NE`, `LT`, `LE`, `GT`, `GE`, `CONTAINS`, `IS_NULL`, and `NOT_NULL`. Comparisons use the sort's byte order on the whole field. They do not parse numbers, ignore case, or trim spaces. `"10"` is less than `"2"`, and `"01"` is not `"1"`. `EQ "Ann"` does not match `Anna`. `CONTAINS` is a case-sensitive literal substring, not a regular expression and not SQL `LIKE`. `%`, `_`, and `\` are ordinary characters. `CONTAINS ""` is true for every non-NULL string, including an empty field.

A NULL passes only `IS_NULL`. It does not pass `NE`, `CONTAINS`, or any of the six comparisons. `NOT_NULL` keeps every non-NULL value. `IS_NULL` and `NOT_NULL` ignore `value`, including a null pointer. The other seven operators accept `""` and reject a null pointer with `filter value is missing`. The two characters `\N` are a literal; they are not turned into a NULL comparison.

`columnCount()` is the child's width. A missing input, a negative column, an operator outside these nine, or a column past a known width is rejected when the plan is built, including an empty table. If allocating the `FilterPlan` object itself fails, the caller still owns the input and deletes it. Once the constructor has started, a failure deletes that input, including a failure while storing the literal, and the caller must not delete it again. An unknown width is checked on every row that is actually read. A fixed-length record is column 0, never NULL, and is compared as its full byte string. The TSV scanner rejects an empty field before a filter sees it. A record that already holds an empty string is a normal non-NULL value: `EQ ""` matches only that field, and `CONTAINS ""` matches it. `init()` does not read the filter's rows ahead. `next()` returns the first match and does not pull the row after it. A rejected row is deleted immediately. Repeated EOF returns NULL and does not read the child again. Stopping early leaves `verified` false. A child read, flush, or check error is returned as that error, including when every row was rejected. One plan can be run again, and two iterators from it do not share a position. After a failure, a later `next()` stays failed.

The literal is stored once. Working memory does not grow with the number of input or output rows: the operator holds the literal and, while `next()` is running, the one child row it has not returned.

`peekNext` reports one passing row that this filter has already pulled, never the next child row. If the child peek is `Unknown`, or the fault hooks are holding extra rows, the filter peek stays `Unknown`. If the child row is larger than the caller's room, the filter returns `NeedRoom` and does not read it. A child that reports real EOF is pulled through `next()`, which is the only path that seals the filter witness.

The filter witness is not the sort's ascending check and not a join summary. The official constructor is still `WitnessPlan(input)`. The observer sees each raw input row before the reducer keeps, drops, or changes it, and it computes the passing rows on its own. It may use the same field view and byte comparison. It does not call the reducer's predicate or read the reducer's output. It keeps a count and a full-row fingerprint sum of every input row, plus a count and an order-sensitive fingerprint fold of the rows that should pass. When the child is a witness, the raw sum has to match that witness, so a row skipped before the observer is not skipped in both. A missing or unfinished summary is not a success. At real EOF the output witness checks the count, the full rows, and that order-sensitive fold. The fold can still collide. An intermediate witness publishes the rows it actually forwarded, so `Filter`, then `Witness`, then `Sort` or `COUNT`, then `Witness` still checks each operator. Official `t18` is `EQ` on `Ann`. Official `t19` is `IS_NULL`.

```
make test-regression  # includes tests/test_filter.py
```

`make test` and `make test-sanitizer` run that file after the set-operation tests.

## Query plans

`Query.exe` lives under `queries/` so the official harness, which compiles every root `*.cpp` without `main`, does not pick it up. Paths are arguments. The demo files are not hard-coded.

```bash
make queries
make query1
make query2
make query3
make query4
make query5
make query6
make test-queries

./Query.exe --query 1 --students PATH --enrollment PATH --output PATH
./Query.exe --query 4 --students PATH --enrollment PATH --courses PATH --output PATH
./Query.exe --query 6 --values PATH --output PATH
```

Queries 2 and 3 use the same inputs as query 1. Query 5 uses `--values` and `--output`, like query 6. `--limit N` stops after N output rows (or before any row when N is 0), destroys the iterator, and does not print `verified 1`. The result file is TSV with no header. Status and errors go to stderr. A failure exits non-zero.

Input schemas, header included, `\N` meaning NULL:

| File | Columns |
| --- | --- |
| students | 0 id, 1 name, 2 year |
| enrollment | 0 id, 1 no, 2 grade |
| courses | 0 no, 1 name |
| values | 0 A, 1 B, then any payload columns |

Comparisons are the existing full-byte order. They do not parse numbers. A NULL join key matches nothing. A NULL grouping key is one group.

| Query | Plan | Output |
| --- | --- | --- |
| 1 | Sort each side on id, `INNER` merge join | students columns, then enrollment columns |
| 2 | `Filter` year `EQ` `junior`, `Filter` grade `EQ` `D`, sort each side on id, `INNER` merge join | same as query 1 |
| 3 | Sort each side on id, `LEFT_OUTER` merge join | same as query 1; unmatched students have NULL in every enrollment column |
| 4 | Sort students and enrollment on id, `INNER` join, sort that result on column 4, sort courses on column 0, `INNER` join with left key `{4}` and right key `{0}` | students, enrollment, then courses |
| 5 | `Sort` `COUNT`, keys `{1}`, counted column `0` | B, decimal count |
| 6 | `Sort` `COUNT`, keys `{1,0}`, `countedColumn=ALL_ROWS`, then `InStream` `COUNT`, keys `{0}`, counted column `1` | B, decimal count of distinct non-NULL A |

The first join in query 4 is ordered by student id. Column 4 is `e.no`. That is not an order on course number, so the second merge join is not valid until that column is sorted. Courses are sorted on their own `no`. Duplicate course numbers stay in the bag: each matching enrollment row pairs with each matching course row.

Query 6 does not filter NULL A first and does not `DISTINCT` the whole input row. The first operator's keys are B then A, so extra payload columns collapse and each distinct `(B, A)` becomes one row: `0 B`, `1 A`, `2` the raw multiplicity of that pair. The second operator groups that output by column 0 and counts column 1. It does not count column 2, and it does not use the original input positions. NULL A contributes no distinct value, but the row remains, so a group whose A values are all NULL is emitted with count 0. NULL B is one group. `"01"` and `"1"` are different values. An empty input emits no row.

Each sort and each join that spills accounts its own `MEMORY_SIZE`. The pipeline does not share one budget. Query 2's filters report the next passing row when the child scan can, so a small filtered result is not spilled only because it came from a filter.

`tests/test_query01.py` through `tests/test_query06.py` each build their own cases. `tests/query_common.py` only shares process setup and the oracles. Queries 1–4 compare a nested-loop bag (`Counter` of full rows, not a set) with the engine output. Queries 5 and 6 compare the full ordered result: a dictionary of non-NULL A for query 5, and a dictionary of sets of non-NULL A for query 6. The oracles do not read engine output. Every successful run requires `verified 1`, the operator-output witness count, and `input-verified 0`. The pure input witnesses are not required to be verified. Failures (bad arguments, a query outside 1–6, a missing path, a missing file, malformed TSV, an output directory) must be non-zero and must not print `verified 1`. `--limit` must not print it either, and temporary directories created by that run must be gone when the process exits.

`make test` and `make test-sanitizer` run these six files. The small-budget runs are separate binaries with `MEMORY_SIZE` 4096 and `HDD_PAGE_SIZE` 128 or 800. `MemHierarchy.h` in the repository is not edited for that. Plan-build `operator new` injection is compiled only when AddressSanitizer is not replacing `operator new`. A sanitized run prints that the injection was not run and does not count it as passed. LeakSanitizer remains unsupported on this platform and is not a pass.

## Spill, resident runs, and the tournament

A batch that fits, including the reducer's state for `DISTINCT` or `COUNT`, is sorted in the pointer vector and returned from `next()`. That path creates no run file and no temp data I/O.

When the next known row does not fit, the sort writes a prefix of the current batch and keeps the rest. The prefix is the oldest input rows. The first spill frees the bytes the new row needs, the final reader, and the disk-row handoff. It does not keep a fixed tail of eight rows, and a row that fits in memory is not spilled because the page size changed. A later spill in the same input frees the shortest prefix that leaves a tail the final stream can open beside the runs already written, plus the run being created. That keeps later runs large. One row past the in-memory capacity writes that gap and keeps the rest. A source that reports `Unknown` or `NeedRoom` still spills the whole non-empty batch. That fallback is unchanged.

The leftover batch is sorted and kept as a resident run when that tail, with one reader per existing run, still fits. It is mixed with the disk runs in the final tournament. The final stream does not reserve a writer, and a resident source does not reserve a disk reader or a page. If the tail is too large for the runs already on disk, the sort spills one prefix and keeps the largest tail that restores the fan-in. Spilling the whole resident is that same choice when the largest fitting tail is empty. A large input may finish entirely on disk when that is the working set that fits. The choice is `resident_spill_rows` and `keep_rewrite_rows`.

`mergeUntil` separates the intermediate fan-in, which includes a writer, from the final fan-in, which does not. A pass stops once the remaining runs fit in the final fan-in. The pass touches only enough adjacent runs to remove the excess. One group uses the adjacent window with the fewest rows. Several groups share that pass, and a full-size tile is not used when a shorter last group already removes the excess. The search keeps a ring of at most two fan-ins. A longer span is the tail, so a large prefix is copied instead of being rewritten on every round. Merged runs are a contiguous input interval. The produced run keeps the minimum input order of that interval. Non-adjacent runs are not merged. The manifest stays on disk. One pass holds only the current group, and it does not rescan the manifest once per group.

The k-way merge is a winner tree. Leaves sit on a power-of-two base. A negative leaf is exhausted and loses without a key comparison. Building the tree is one bottom-up pass, at most one comparison per internal node. Replacing the winner replays one path, about `log2` of the leaf count, instead of a heap pop and a separate push. Equal keys keep the smaller input order. The tree buffer is charged before it is filled, including a capacity that rounds above the reserved length. Resident and disk leaves use the same `compareRows`.

`comparisonCount` is run-generation comparisons plus those tree comparisons. Field comparisons, witness checks, `DISTINCT` equality, and `COUNT` grouping stay on their own counters. `log2(N!)` uses the sort's input row count. N of 0 or 1 does not divide by zero. A duplicated or already ordered input can be below `log2(N!)`. That quantity is not a per-input lower bound.

Run statistics are one bounded stderr line, `sort-stats-runs`. It reports input rows, initial disk runs, resident rows and bytes, the sum and the min/max of the initial disk runs, intermediate merge input and output, the final streaming read, and manifest I/O separate from run-data I/O. `initial_disk_rows + resident_rows` is the input row count. Intermediate rows are rewrites, not new input. `write_bytes` and `fwrite_bytes` count `fwrite` calls, including the 8-byte row-count rewrite in `RunWriter::finish`. `serialized_run_bytes` is the run file size without that rewrite. `read_bytes` counts `fread` calls. None of these is a physical disk transfer or Scan input I/O. Accounted memory is the ledger.

Reproduce the before/after tables with:

```bash
python3 bench/collect_stats.py current bench/current
python3 tests/test_graceful.py --flags="-g -Og -D_DEBUG -Wall -std=c++11 -pedantic -I. -I$(xcrun --show-sdk-path)/usr/include/c++/v1"
```

`bench/baseline/stats.csv` and the previous `bench/after/stats.csv` are kept as recorded. `bench/MEASUREMENT.txt` says which columns in those files are not a baseline. A new measurement is `bench/current/stats.csv`. `bench/graceful/boundary.csv` is the normal graceful run. A sanitized run writes `bench/graceful/boundary-sanitizer.csv` and does not replace the normal file. When `alloc_tracked` is 0, `alloc_peak` is `unmeasured`.

`tests/test_graceful.py` searches the no-spill boundary and the fan-in boundary. It checks spill rows, serialized bytes, and intermediate rewrite bytes. It does not use wall-clock as a pass/fail.

## Known limitations

- `MEMORY_SIZE` bounds one sort's accounted working memory. It does not bound allocator overhead, other operators, or the process RSS. TSV input that fits is sorted in memory. A source that cannot report the next row's size still spills a non-empty batch before reading another row.
- Run byte counts describe delivered reads and program writes, not physical disk transfers. Raw pread bytes are reported separately.
- Advanced forecasting is not implemented; OVC is limited to the final merge. Optional read-ahead covers one final-merge run; intermediate merges and Join replay stay synchronous. The logical spill and merge counts are discrete, not a continuous function of N.
- The witness fingerprint can collide. It is not a proof that two multisets are equal. The multiset sum is commutative, so an off-by-one in one row can cancel an opposite off-by-one in another. COUNT output is folded with a multiply-xor so that pair does not compare equal. A collision can still happen. The expected DISTINCT summary also treats two adjacent rows with the same fingerprint as one unique row, so a collision fails a correct result instead of accepting a wrong one. The Python oracle compares the full rows.
- `COUNT_DISTINCT` throws `PlanError`. It does not produce an empty result. Query 6 does not use that mode. `UNION`, `INTERSECT`, and `DIFFERENCE` are implemented on TSV. A fixed-length record still throws `MergeJoin supports TSV records only`. `DISTINCT` on a key list that does not cover every column also throws, rather than deduplicating on the named columns only. `COUNT` with an empty key list throws as well. `INNER`, the three outer joins, `LEFT_SEMI`, `RIGHT_SEMI`, `LEFT_ANTI`, `RIGHT_ANTI`, the three set operations, `Filter`, and query plans 1–6 are implemented. Queries 7 and 8, non-INNER HashJoin variants, and external hash join are not implemented. The spill and merge steps, cache-sized subruns, and optional single-run read-ahead and final-merge OVC are implemented. A `Filter` or `MergeJoin` that can see the next output size reports that row. A source that still returns `Unknown` is spilled as a whole batch. Passing official `t01`–`t19` does not mean the rubric is complete.
- The join witness adds 64-bit products of row hashes. Different pairings can collide, and a wrapped sum can overflow without being detected as a collision. It is not a proof of the cartesian product. The Python oracle compares the full rows.
- DISTINCT removes duplicates while producing the final ordered output. COUNT aggregates on that same final stream. Intermediate runs still contain the original rows, so a run can be larger than the distinct or grouped result. The final pass keeps the open group's key charged in the sort's ledger.
- Fixed-length records are still one byte string compared with `memcmp`. TSV keys are the selected columns, NULL first, then raw string order.
- Random generation is C `rand` after `srand`. Only the `unsigned int` seed is significant.
- The Python oracle compares record bytes. It does not rebuild `rand()`, so generated runs are checked by repeating the same seed and by checking the statistics bound, while file runs are checked against `sorted()`.
- LeakSanitizer is not available on this platform. Record ownership on the exception paths is checked with live-object counters.
- Stopping before end of input closes the output file from the destructor. That path does not throw, so a flush error is reported only by `next()` at end of input or by `commit()`.


### In-memory INNER HashJoin

`HashJoinPlan(left, right, leftKeys, rightKeys, INNER)` accepts unsorted TSV
sources and always builds the right side. It does not sort either input.
`init()` initializes both children without pulling rows itself. The first
`next()` exhausts the right child into the hash table and independent observer,
then pulls only enough left rows to produce the first match. Subsequent calls
retain one probe row and a bucket cursor, returning one pair at a time. Even
when the right side is empty, the left side is exhausted before verification.
The output is the original left columns followed by the original right columns;
`columnCount()` is their sum. Left rows are visited in input order, and their
matches follow the current bucket chain. Insertion and rehash can reverse that
chain. Results are not key sorted and right duplicate order is not promised.

Any NULL key component prevents a match; NULL payloads survive. Every duplicate
is retained: m left rows and n right rows with the same non-NULL key produce
m*n pairs. Keys compare full bytes, including binary and empty strings in direct
Records. Numeric strings are not converted. Hashing includes length-delimited
key values in tuple order, without physical column indices or payloads, so
left `{2,0}` can match right `{1,3}`. Hash equality is followed by complete key
equality. The existing TSV scanner continues to reject empty TSV fields; use
its existing `\N` representation for NULL. No TSV format rules were changed.

Only INNER is accepted. All seven other HashJoin types, missing/unequal/empty
key lists, and known invalid indices (even empty tables) throw `PlanError`.
Known fixed-record sources are rejected at construction. `Plan::recordKind()`
lets Scan, Filter, Witness, Sort, InStream, Write and join plans publish or
forward this information. Custom sources may report unknown; their Record kind,
keys and stable schema are checked on handoff. An empty opaque source cannot
reveal a kind or width it does not publish. Existing MergeJoin variants and set
operations keep their implementations.

A successful HashJoinPlan constructor owns both children. If allocation,
key-vector copying, or constructor validation throws, both children remain
caller-owned, matching the keyed MergeJoin constructor/factory contract. Keep
children guarded until construction succeeds:

```cpp
#include <memory>
#include "HashJoin.h"
#include "Scan.h"
#include "Witness.h"

std::vector<int> lk{2, 0}, rk{1, 3};
std::unique_ptr<Plan> left(new ScanPlan("left.tsv"));
std::unique_ptr<Plan> right(new ScanPlan("right.tsv"));
std::unique_ptr<Plan> join(new HashJoinPlan(left.get(), right.get(), lk, rk));
left.release(); right.release();
std::unique_ptr<Plan> checked(new WitnessPlan(join.get()));
join.release();
std::unique_ptr<Iterator> it(checked->init());
while (std::unique_ptr<Record> row{it->next()}) {
    if (!row->write(stdout)) throw PlanError("output write failed");
}
```

Both child iterators are guarded during init, including right-init and outer
iterator-allocation failure. Each execution has its own table, probe cursor,
summary and sticky failure. An exception frees the table, observer and probe,
and destroys both child iterators immediately, closing their resources;
later `next()` calls throw rather than returning EOF. Early destruction frees
all retained rows. There are no HashJoin workers or temporary directories.

The budget is **one operator's controlled operator-new working set**, not RSS
or a shared pipeline budget. Exactly sized bucket arrays, intrusive nodes,
build Records (actual vector/string capacities), probe Record, independent
observer nodes/key buffers, and pending output are counted. Rehash charges the
new pointer array while the old array and all rows still exist. Output charges
its Record, exact field buffer and directly constructed string heaps before
allocation; there is no output product buffer or key temporary allocation.
The fixed iterator control object, plan/key vectors, child-owned prefetch,
caller-owned returned rows, FILE/libc allocations and native stacks follow the
existing operator contract and are outside that working set. Observer summaries
and AVL control pointers are embedded in the control object; every dynamic byte
of the observer is charged. No estimated standard-container node overhead or
malloc-backed operator structures are used.

A Known preview is checked/reserved before row handoff. NeedRoom is refused;
Unknown sources are never assumed to repeat a previous size. For Unknown, the
child has already allocated and transferred the returned row when its cost
becomes known. Measurement adopts it immediately, even if admission then fails;
the local guard deletes it. Thus an oversized opaque handoff can exceed the
independent budget peak on that failed attempt, which the refusal tests report
explicitly. Known oversize previews are refused before handoff. The operator
cannot prevent allocations inside an opaque child. Successful executions
enforce both the ledger and the independent
allocation-identity peak. The measurement uses the existing per-owner scopes,
adopts only the returned Record's live blocks, and detaches outputs at handoff.
Allocation visitation includes heaps retained in logically NULL direct-Record
fields, matching `accountedBytes()`; NULL semantics do not erase ownership.
Child scratch freed before return and child prefetch are not adopted. Build
admission, observer insertion, probe handoff, rehash and output construction each
check their actual simultaneous working set; a fitting build alone does not
guarantee that a later probe/output fits. Insufficient memory throws PlanError
and retains failure status. This version has **no external hash join**, spill,
partitioning or recursive splitting; use a smaller right table or another plan.

The always-enabled observer has a separate AVL exact-key index with its own
length-delimited key copies. Original right rows update counts and two R-tagged
fingerprint sums *before* reducer insertion. Original left rows query this index
*before* reducer lookup/skip and add the corresponding expected count and
L/R-tagged fingerprint products. It never consults buckets, candidate chains,
reducer fault flags or actual output. Child Witness raw summaries are checked
at exhaustion. Expected becomes complete only after both children finish and a
final `next()` returns NULL. Outer Witness verifies the output against it;
partial consumption and failures do not verify. Fingerprints can collide; the
independent Python nested-loop oracle separately compares complete output row
multisets and multiplicities.

`tests/adapters/EnginePlans.h` maps the public constructor to this implementation
and enables `CS764_HAS_HASH_JOIN`. The official suite is unchanged byte for byte;
the runner passes its optional `--adapter` via the official Makefile's `ADAPTER`
parameter while preserving manifest checks and strict per-test PASS checking.
The public suite has 19 basic tests and does not itself exercise HashJoin; the
project test includes a real-adapter smoke test.

```sh
make test-hash-join
make bench-hash-join
make test-public
make test
make test-sanitizer
```

The HashJoin suite includes shuffled full-row oracles, forced collisions,
composite/null/binary/length-boundary cases, Sort composition, independent
Witness reducer faults, repeated EOF/init, interleaving, a virtual 40-million-pair
prefix, bounded live Records across 20,000 probes, 4096-byte admission/rehash
boundaries, child failures, allocation-site failures, a successive operator-new
failure scan and an actual WritePlan write failure. It checks Record/iterator,
new/delete, descriptor and global temp-directory balances *before process exit*.
Suites that count global directories run sequentially. Under ASan, independent
operator-new measurement and operator-new injection are explicitly NOT-RUN;
deterministic exception sites still run. Unsupported LSan is NOT-RUN, not passed.

`bench/hash-join/stats.csv` records base/dirty/seed, separate operator budgets,
build/probe/output rows, buckets/load/rehashes, key hash byte work, candidate and
full-key equality checks, separate observer comparison/key/storage costs,
ledger/independent peaks, full-row oracle results and Sort+MergeJoin results on
the same unsorted rows. The unique-key case asserts bucket lookup visits far
fewer candidates than build_rows*probe_rows. Heavy duplication incurs the output
product, and forced collisions can incur that many candidate visits even with
no matches. AVL observation adds O(log distinct_keys) comparisons per non-NULL
row, plus byte comparison/fingerprint work and copied key storage. No elapsed
speed threshold, universal linear-time claim or guaranteed advantage over merge
join is made. Each Sort, HashJoin and MergeJoin in a pipeline has its own budget.


### Optional multi-tier external merge sort

Whole-run placement, logical SSD/HDD quotas and mixed-tier final merges are
implemented. The feature defaults **off**. Both tiers use the existing
`HDD_PAGE_SIZE` run buffer and read-ahead layout. **Per-tier buffer tuning is not
implemented; `SSD_PAGE_SIZE` is not used.** There is no background migration,
compression, key partitioning or advanced tier scheduler.

The official SortPlan constructors are unchanged. Configure before init:

```cpp
sort->setStorageTiersEnabled(true);
sort->setStorageTierDirectories(ssdRoot, hddRoot); // std::string or C strings
sort->setStorageTierLimits(ssdBytes, hddBytes);
```

Both roots must be explicitly supplied, already exist and be directories.
Relative paths and spaces are supported. Roots longer than 400 bytes are safely
rejected to leave room in checked path buffers for owned names and run leaves.
Each iterator copies its configuration at init. Later setter calls affect future
iterators only. Quotas, owned directories and reservations belong to that one
iterator; repeated init and interleaved plans do not share mutable quota state.

Defaults come from `SSD_SIZE` and `HDD_SIZE` in MemHierarchy.h. SSD limit zero
means SSD is disabled. HDD limit zero means unlimited. Runtime limits may only
shrink these settings: values above a nonzero compiled limit are rejected, and
HDD zero cannot bypass a nonzero `HDD_SIZE`. A compiled SSD size of zero cannot
be enabled with a runtime argument. These are **per-SortIterator logical run-file
byte quotas**, not filesystem block usage, device-wide capacity, RSS or a shared
pipeline limit. Concurrent iterators can therefore collectively exceed one
iterator's quota.

Test.exe accepts these options (both separated and `--option=value` syntax):

```sh
./Test.exe --count 100000 --size 8 --input input.txt --output output.txt \
  --storage-tiers on --ssd-dir "/Volumes/Fast Disk/sort" \
  --hdd-dir "/Volumes/Bulk Disk/sort" --ssd-limit 50000000 --hdd-limit 0
```

`--storage-tiers off` retains the original single-tier path. The external driver
uses corresponding trailing tokens: `storage-tiers=on|off`, `ssd-dir=PATH`,
`hdd-dir=PATH`, `ssd-limit=BYTES`, `hdd-limit=BYTES`. Pass a token containing
spaces as one quoted argument. Missing/duplicate values, negatives, overflow,
trailing garbage, absent/non-directory/overlong roots and static-cap bypasses
are errors.

No owned directories are made for an in-memory execution. At the first spill,
`mkdtemp` creates one unique child below each root. Even equal roots get distinct
owned children. The iterator owns those children only: roots, sentinels and
other executions are never removed or scanned to infer capacity. Failure after
either mkdtemp/string copy cleans any directories already created. Manifest
updates use a temporary file and rename inside the HDD owned directory; runs
are never renamed across tiers.

Before each run, the sorter calculates its exact version-1 serialized size:
32-byte header, fixed payload bytes or TSV's per-column NULL tags and non-NULL
4-byte lengths plus text bytes. In intermediate merges this is 32 plus each
input's serialized size minus its header, with checked arithmetic. The writer's
8-byte row-count overwrite counts as program write traffic, not additional file
space. If SSD's committed + reserved + output size fits, reserve SSD; otherwise
reserve HDD directly. A run bigger than SSD's quota goes directly to HDD. If
HDD also cannot fit, throw PlanError. Genuine directory, I/O, close and corruption
errors propagate; they are not converted into a successful placement fallback.

A reservation exists before writer allocation/open. Only successful flush/close
and actual file-length verification convert it to committed bytes. Rollback
closes the writer and removes the partial file; an unlink failure retains the
reservation until owned-directory cleanup succeeds. Intermediate inputs remain
committed while their output is reserved and written. Their readers close and
unlink must succeed before quota is released. Later outputs may reuse freed SSD
space. No temporary deduction of still-existing input files makes an output fit.

Every manifest record can recover tier, sequence, original interval order, rows,
format and serialized size. It is still 40 bytes in the bounded in-memory window;
the legacy off manifest remains 36 bytes on disk, and tier mode uses 44. A bounded
final window stays live for consumption-time deletion and quota release; the
on-mode admission reserves replacement overlap beside that window. All reads and
deletes route through the recorded tier. Header/format/rows/length are checked
against the manifest before reading. Adjacent merge scheduling, original-order
ties, resident leaves, DISTINCT, COUNT, OVC and read-ahead keep their semantics.
Placement does not change key intervals or add demonstration-only rewrites.

The controlled operator-new ledger includes the optional state object, copied
root strings, both owned-directory string heaps **before** first-spill allocation,
retained manifest window, run writer/readers and their common page buffers, plus
all existing records/arrays/overlaps. The retained child Witness summary is
reserved in on mode. Witness control objects are excluded by actual allocation
identity, and child failures now mark their Witness run failed/incomplete.
No variable operator metadata is hidden in globals or malloc. Off iterators do
not allocate tier state or copy tier paths; the TempSpace and DiskRun in-memory
sizes retain the old off-path costs. Mode-on metadata can change spill/fan-in
boundaries; that necessary cost is reported rather than masked by changing old
thresholds. The accepted decoder capacity, disk-head growth, DISTINCT overlap
and COUNT projection reserves remain in place.

On terminal EOF or failure, readers/workers stop and close before run deletion.
Both owned directories, reservations and logical usage are cleaned; early
delete follows the same order. Failure stays sticky and output summaries remain
failed/incomplete, so Witness cannot verify a failed/partial execution.

`sort-stats-tiers` reports `tier_` fields for requested/configured enablement,
limits, initial/intermediate run counts/rows/serialized bytes, per-tier delivered
read and fwrite bytes, current committed/reserved and peak occupied bytes,
quota fallbacks, committed-run deletion/release and reuse, mixed-input merge
groups, resident+disk groups and device IDs. In-memory cases have zero runs and
owned directories even when configuration is enabled. Control/manifest files
always live in the HDD owned directory and are **excluded from quotas**
(`tier_control_quota=0`); `tier_control_read/write` report them separately.
Run write counters include the 8-byte overwrite; occupancy does not. Read-ahead
raw/discarded bytes stay in the existing read-ahead statistics. Program
fread/fwrite/pread counters are not physical device I/O.

Equal root `st_dev` IDs establish the same filesystem. Different IDs do not
establish that the devices are physically SSD and HDD. The role labels come
from user configuration. The automated tests, demo and benchmark use two
ordinary temporary roots and report **logical-tier validation; hardware benefit
NOT-MEASURED**. Real media validation requires user-selected roots on known
physical devices; this implementation does not require that hardware to test
placement and correctness and never inserts sleeps to simulate it.

```sh
make test-storage-tiers
make demo-storage-tiers
make bench-storage-tiers
```

The demo compiles an 8192-byte-memory/128-byte-common-page driver, generates
actual mixed runs, checks full output, prints device/tier/memory statistics and
cleans its dedicated temporary roots. The benchmark uses 65536 bytes and a
4096-byte common page, covers in-memory/all-HDD/all-SSD/mixed and multi-round
controls, and writes only `bench/storage-tiers/stats.csv`. It records base/dirty,
seed, settings, full-row oracle, schedule/rewrite, per-tier I/O/quota and memory.
HDD logical-byte savings are attributed to placement only when the compared
schedules match; otherwise the difference is marked NOT-ATTRIBUTED. No wall-clock
threshold or physical speedup claim is used.

The suite includes exact/one-byte quota boundaries with real version-1 run
files, input/output occupancy overlap, SSD reuse, same-root sentinels, actual
mixed reader groups and resident leaves, stable fixed/TSV oracles, NULL/composite
and non-natural keys, DISTINCT/COUNT, path/static-cap CLI checks, iterator
snapshots/interleaving, directory/reservation/write/flush/close/read/delete
failures, both-tier corruption/truncation/tails, live-worker early deletion and
errors, and an ordinary operator-new failure scan. It checks Records, iterators,
new/delete balance, workers, descriptors, owned directories, state and
reservations before process exit. All 32 adaptive x cache x read-ahead x OVC x
tiers combinations use the same genuinely external input and report actual
activation/fallback separately. Tests are also integrated into normal and
sanitizer regression and run sequentially with other global-directory counters.
ASan operator-new injection/independent allocation measurement are NOT-RUN;
unsupported LSan is NOT-RUN and not counted as passed.

## Starter code history

The instructor described the original starter as follows.

> The paragraph above is the instructor's description of the starter code. The in-memory bubble sort has since been replaced; see the status section below. Plan names are unchanged: `Scan`, `Sort`, `Filter`, `InStream`, `Witness`, `MergeJoin`. `Filter::next` returns `Record *`. Filter, InStream, and MergeJoin construct with the official signatures and throw `PlanError` instead of returning an empty result.

The current project replaced that bubble sort with stable bottom-up merge sort and added external runs, keyed TSV records, the filter iterator and the operators documented above.
