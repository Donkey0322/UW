# CS764 — Topics in Database Management Systems

The course work in this folder is the final project: an iterator-based query engine in C++. Build, run, and test instructions are in [project/README.md](project/README.md).

C++11 · GNU Make · POSIX threads

## Project

[project](project) implements the operators the assignment names and keeps those names: `Scan`, `Sort`, `Filter`, `InStream`, `Witness`, and `MergeJoin`.

| Piece | What it does |
| --- | --- |
| Scan, write, filter | Fixed-length records and header-free TSV, including NULL, with nine filter predicates |
| Sort | Stable internal and external merge sort, with a per-sort memory budget and graceful degradation when the budget is tight |
| DISTINCT and COUNT | Full-row duplicate removal in the sort and in a stream, plus `COUNT(*)` and `COUNT(column)` |
| Joins | Inner, left / right / full outer, left / right semi, and left / right anti, all as merge joins |
| Sets | UNION, INTERSECT, and DIFFERENCE on sorted full rows |
| Queries 1–6 | Student–enrollment joins, a filtered join, a left outer join, a three-way join, `COUNT`, and `COUNT DISTINCT` via two operators |

From `project/`:

```sh
make
make test-public
make test
make query1
```

`make test-public` runs the instructor’s 19 C++ tests. `make test` runs the regression suite and then those same tests. Extra-credit pieces (read-ahead, offset-value coding, cache-sized runs, adaptive sort, an in-memory hash join, and a multi-tier merge) are partial and called out in the project README.
