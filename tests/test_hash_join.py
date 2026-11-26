#!/usr/bin/env python3
"""Unsorted INNER hash join: full-row nested-loop oracle and resource checks."""
import collections
import os
import random
import subprocess
import sys
import tempfile

import test_cache_runs as h


def compile_driver(directory, memory=65536):
    old = h.FLAGS
    try:
        h.FLAGS = old + " -DCS764_HASH_JOIN_TEST"
        return h.compile_driver(directory, memory=memory, page=128)
    finally:
        h.FLAGS = old


def oracle(left, right, lk, rk):
    # Independent nested loop; no use of the engine's hash/equality/summary.
    return collections.Counter(
        tuple(a) + tuple(b)
        for a in left for b in right
        if all(a[x] is not None and b[y] is not None and a[x] == b[y]
               for x, y in zip(lk, rk)))


def write_table(path, rows, width):
    h.write_tsv(path, rows, "\t".join("c%d" % i for i in range(width)))


def read_output(path):
    with open(path, encoding="utf-8") as handle:
        return [tuple(None if x == "\\N" else x for x in line.rstrip("\n").split("\t"))
                for line in handle]


def run_case(binary, work, left, right, lk=(0,), rk=(0,), widths=(2, 2),
             fault=0, collision=False, limit=-1, source="scan", sorted_output=False,
             mode="run", expect_error=False):
    a, b, out = [os.path.join(work, name) for name in ("left.tsv", "right.tsv", "out.tsv")]
    write_table(a, left, widths[0]); write_table(b, right, widths[1])
    proc = h.run(binary, ["hash-probe", mode, a, b, out,
                          ",".join(map(str, lk)), ",".join(map(str, rk)), str(fault),
                          str(int(collision)), str(limit), str(int(sorted_output)), source])
    assert proc.returncode == (1 if expect_error else 0), proc.stdout + proc.stderr
    assert "CLEANUP" in proc.stdout and "ok=1" in proc.stdout, proc.stdout + proc.stderr
    result = read_output(out)
    if not expect_error and limit < 0:
        want_left = [r for r in left if r[0] is not None] if source == "filter" else left
        want_right = [r for r in right if r[0] is not None] if source == "filter" else right
        assert collections.Counter(result) == oracle(want_left, want_right, lk, rk), (result, proc.stdout)
        if sorted_output:
            key = lambda row: tuple((x is not None, x or "") for x in row)
            assert result == sorted(result, key=key)
    stats = None
    for line in proc.stdout.splitlines():
        if line.startswith("HASH "):
            stats = h.fields(line)
    if stats and not expect_error:
        assert int(stats["ledger_peak"]) <= int(stats["budget"]), stats
        if stats["alloc_tracked"] == "1":
            assert int(stats["independent_peak"]) <= int(stats["budget"]), stats
            assert int(stats["independent_peak"]) <= int(stats["ledger_peak"]), stats
        if limit < 0:
            assert stats["verified"] == stats["complete"] == "1", stats
    return result, stats, proc


def main():
    with tempfile.TemporaryDirectory(prefix="hash-join-") as work:
        normal = compile_driver(os.path.join(work, "normal"))
        small = compile_driver(os.path.join(work, "small"), 4096)
        def positive():
            datasets = [([], []), ([], [("a", "R")]), ([("a", "L")], []),
                        ([("a", "L")], [("a", "R")]),
                        ([("a", "L")], [("b", "R")]),
                        ([("k", "L")] * 3, [("k", "R")] * 7),
                        ([(None, "L"), ("k", None), ("01", "n"), ("1", "m"), ("10", "z")],
                         [(None, "R"), ("k", None), ("1", "x"), ("10", "y"), ("01", "v")])]
            for a, b in datasets:
                for collision in (False, True):
                    run_case(normal, work, a, b, collision=collision)
            for source in ("scan", "hidden", "opaque", "room", "room-unknown", "filter"):
                a = [(str(i % 9), "L%d" % i) for i in range(30)] + [(None, "null")]
                b = [(str(i % 11), "R%d" % i) for i in range(24)]
                for order in (0, 1, 2):
                    if order == 1: a.reverse(); b.reverse()
                    if order == 2: random.Random(714).shuffle(a); random.Random(81).shuffle(b)
                    run_case(normal, work, a, b, source=source)
            rng = random.Random(714)
            values = [None, "a", "b", "ab", "c", "bc", "01", "1", "10"]
            for trial in range(60):
                a = [tuple(rng.choice(values) for _ in range(3)) for _ in range(rng.randrange(20))]
                b = [tuple(rng.choice(values) for _ in range(4)) for _ in range(rng.randrange(20))]
                run_case(normal, work, a, b, (2, 0), (1, 3), (3, 4), collision=trial % 2 == 0)
            # Identical concatenated bytes, distinct tuple boundaries.
            run_case(normal, work, [("ab", "c"), ("a", "bc")], [("a", "bc"), ("ab", "c")], (0, 1), (0, 1))
            run_case(normal, work, [("second", "left payload", "first")],
                     [("right payload", "first", None, "second")], (2, 0), (1, 3), (3, 4))
            _, collision_stats, _ = run_case(normal, work,
                [(str(i), "L") for i in range(30)], [(str(i), "R") for i in range(20)], collision=True)
            assert int(collision_stats["candidates"]) == 600 and int(collision_stats["output"]) == 20
            print("  forced_collision candidates=600 equality=600 output=20 full_row_oracle=PASS")
            for n in (1, 22, 23, 28, 31, 32, 47, 48, 127, 1024):
                run_case(normal, work, [("k" * n, "L"), (None, "x")], [("k" * n, "R"), (None, None)])
        h.case("HashJoin full-row oracle: empty/duplicates/NULL/mapping/order/collisions/lengths", positive)
        h.case("HashJoin project adapter smoke and HashJoin -> Sort -> Witness schema", lambda: (
            run_case(normal, work, [("z", "L"), ("a", "M")], [("a", "R"), ("z", "S")], mode="adapter"),
            run_case(normal, work, [("z", "L"), ("a", "M")], [("a", "R"), ("z", "S")], sorted_output=True)))
        def negative():
            a = [("k", "a", "L"), ("k", "b", "X"), (None, "n", "NL"), ("k", "a", "L2")]
            b = [("k", "a", "R"), ("k", "a", "R2"), ("k", "b", "Y"), (None, "n", "NR"), ("z", "a", "Z")]
            want = oracle(a, b, (0, 1), (0, 1))
            for fault in range(1, 13):
                collision = fault == 5
                result, _, p = run_case(normal, work, a, b, (0, 1), (0, 1), (3, 3),
                                         fault=fault, collision=collision, expect_error=True)
                assert collections.Counter(result) != want, (fault, "fault did not change output")
                if fault == 9: assert result, "group-drop defect also removed every other group"
                if fault in (11, 12): assert len(result) == sum(want.values()), "payload/side fault changed row count"
                assert "witness:" in p.stdout.lower(), (fault, p.stdout)
                print("  reducer_fault=%d changed_full_rows=1 Witness_rejected=1 exit=1" % fault)
        h.case("HashJoin independent Witness rejects 12 real reducer defects", negative)
        def memory():
            _, sample, _ = run_case(small, work, [("a", "L"), ("b", "M")], [("b", "R"), ("a", "S")])
            print("  budget=4096 output=%s ledger_peak=%s independent_peak=%s" %
                  (sample["output"], sample["ledger_peak"], sample["independent_peak"]))
            successes, rejects, rehashed = 0, 0, False
            # Straddle admission and rehash boundaries without relaxing them.
            for n in range(1, 30):
                a = [(str(i), "L") for i in range(3)]
                b = [(str(i), "R") for i in range(n)]
                try:
                    _, s, _ = run_case(small, work, a, b)
                except AssertionError as exc:
                    # Re-run with explicit expected error, still enforce cleanup.
                    _, s, p = run_case(small, work, a, b, expect_error=True)
                    assert "does not fit" in p.stdout, p.stdout
                    rejects += 1
                else:
                    successes += 1; rehashed |= int(s["rehashes"]) > 0
            assert successes > 5 and rejects > 5 and rehashed, (successes, rejects, rehashed)
            for source in ("scan", "opaque", "room", "room-unknown"):
                for a, b in [([("k", "L")], [("k", "R")] * 80),
                             ([("k", "x" * 5000)], [("k", "R")]),
                             ([("k", "x" * 1700)], [("k", "y" * 1100)]),
                             ([("k", "L")], [("s" * 5000, "R")])]:
                    _, _, p = run_case(small, work, a, b, source=source, expect_error=True)
                    assert "does not fit" in p.stdout, p.stdout
            _, duplicate_stats, _ = run_case(small, work, [("0", "L")], [("0", "R")] * 17)
            _, unique_stats, p = run_case(small, work, [("0", "L")], [(str(i), "R") for i in range(17)], expect_error=True)
            assert int(duplicate_stats["observer_bytes"]) < int(unique_stats["observer_bytes"])
            assert "does not fit" in p.stdout
            # Returned rows belong to HashJoin even when an opaque source
            # reveals an oversized row only AFTER allocating/transferring it.
            for source in ("scan", "opaque", "room-unknown"):
                _, s, p = run_case(small, work, [("k", "x" * 5000)], [("k", "R")],
                                    source=source, expect_error=True)
                assert s["failed"] == "1" and s["complete"] == s["verified"] == "0"
                if s["alloc_tracked"] == "1":
                    assert (int(s["independent_peak"]) > 4096) == (source != "scan"), s
                print("  oversized_probe source=%s exit=1 ledger_peak=%s independent_peak=%s tracked=%s" %
                      (source, s["ledger_peak"], s["independent_peak"], s["alloc_tracked"]))
            print("  budget=4096 successes=%d refusals=%d rehash_success=1" % (successes, rejects))
        h.case("HashJoin admission, observer, rehash, oversized build/probe/output and cleanup", memory)
        def lifecycle():
            a = [("k", "L%d" % i) for i in range(8)]
            b = [("k", "R%d" % i) for i in range(20)]
            for source in ("left-init", "right-init", "right-first", "right-late", "left-first", "left-late"):
                rows, _, p = run_case(normal, work, a, b, source=source, expect_error=True)
                assert "child" in p.stdout
                if source == "left-late": assert rows, "late probe failure before output"
            paths = [os.path.join(work, p) for p in ("left.tsv", "right.tsv")]
            write_table(paths[0], a, 2); write_table(paths[1], b, 2)
            for mode in ("failures", "validation"):
                p = h.run(normal, ["hash-probe", mode] + paths, timeout=180)
                assert p.returncode == 0 and "CLEANUP" in p.stdout, p.stdout + p.stderr
                print("\n".join(line for line in p.stdout.splitlines() if not line.startswith(h.SRC)))
            p = h.run(normal, ["hash-probe", "write-failure"])
            assert p.returncode == 0 and "CLEANUP" in p.stdout, p.stdout + p.stderr
            print("\n".join(line for line in p.stdout.splitlines() if not line.startswith(h.SRC)))
            p = h.run(normal, ["hash-probe", "direct"])
            assert p.returncode == 0 and "CLEANUP" in p.stdout, p.stdout + p.stderr
            print("\n".join(line for line in p.stdout.splitlines() if not line.startswith(h.SRC)))
        h.case("HashJoin deterministic/new failures, ownership, sticky states, streaming and binary Records", lifecycle)
    if h.SANITIZER:
        print("NOT-RUN operator-new injection and independent allocation measurement under ASan")
    print("hash-join: %d passed, %d failed" % (h.PASSED, h.FAILED))
    return bool(h.FAILED)


if __name__ == "__main__":
    sys.exit(main())
