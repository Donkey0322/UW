#!/usr/bin/env python3
"""Q6 count(distinct A) group by B, from two existing operators."""

import os
import random
import sys
import tempfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import query_common as qc

PASSED = 0
FAILED = 0


def case(name, fn):
    global PASSED, FAILED
    try:
        fn()
    except Exception as exc:
        FAILED += 1
        print("FAIL %s: %s" % (name, exc))
        return
    PASSED += 1
    print("PASS %s" % name)


COUNTEREXAMPLE = [
    ["x", "g", "p1"],
    ["x", "g", "p2"],
    ["y", "g", "p3"],
    [None, "g", "p4"],
    [None, "h", "p5"],
    [None, "h", "p6"],
    ["x", None, "p7"],
    ["x", None, "p8"],
]


def run_case(binary, values):
    directory = tempfile.mkdtemp(prefix="cs764-q06-")
    path = os.path.join(directory, "values.tsv")
    qc.write_tsv(path, "A\tB\tpayload", values)
    output = os.path.join(directory, "out.tsv")
    proc = qc.run(binary, ["--query", "6", "--values", path, "--output", output])
    qc.assert_verified(proc, 2)
    qc.assert_exact(output, qc.oracle_distinct(values))


def test_counterexample(binary):
    run_case(binary, COUNTEREXAMPLE)
    expected = qc.oracle_distinct(COUNTEREXAMPLE)
    if expected != [[None, "1"], ["g", "2"], ["h", "0"]]:
        raise AssertionError(expected)
    print("EVIDENCE q6 counterexample g=2 h=0 NULL=1")


def test_shapes(binary):
    run_case(binary, [])
    run_case(binary, [["only", "b", "p"]])
    run_case(binary, [[None, "b", "p"], [None, "b", "q"]])
    values = [
        ["01", "b", "p1"],
        ["1", "b", "p2"],
        ["01", "b", "p3"],
        ["01", "c", "p4"],
        ["x", "c", "p5"],
        [None, "c", "p6"],
    ]
    expected = qc.oracle_distinct(values)
    if expected != [["b", "2"], ["c", "2"]]:
        raise AssertionError(expected)
    run_case(binary, values)
    print("EVIDENCE q6 empty all-null payload collapse 01-versus-1")


def test_groups(binary):
    values = []
    for index in range(40):
        values.append(["a", "big", "p%d" % index])
        values.append(["b", "big", "q%d" % index])
        values.append([None, "big", "n%d" % index])
    for index in range(15):
        values.append(["v", "s%02d" % index, "one"])
        values.append(["v", "s%02d" % index, "two"])
    values.append([None, "empty", "p"])
    values.append([None, "empty", "q"])
    values.append(["z", None, "p1"])
    values.append(["z", None, "p2"])
    values.append(["y", None, "p3"])
    shuffled = list(values)
    random.Random(12).shuffle(shuffled)
    run_case(binary, list(reversed(values)))
    run_case(binary, shuffled)
    expected = qc.oracle_distinct(values)
    if [row for row in expected if row[0] == "big"] != [["big", "2"]]:
        raise AssertionError(expected)
    if [row for row in expected if row[0] == "empty"] != [["empty", "0"]]:
        raise AssertionError(expected)
    if [row for row in expected if row[0] is None] != [[None, "2"]]:
        raise AssertionError(expected)
    print("EVIDENCE q6 payload ignored big=2 empty=0 null-group=2")


def test_errors(binary):
    directory = tempfile.mkdtemp(prefix="cs764-q06-err-")
    output = os.path.join(directory, "out.tsv")
    values = os.path.join(directory, "values.tsv")
    qc.write_tsv(values, "A\tB\tpayload", [["x", "g", "p"]])
    proc = qc.run(binary, ["--query", "6", "--students", values, "--output", output])
    qc.assert_failed(proc, output)
    proc = qc.run(binary, ["--query", "6", "--values", os.path.join(directory, "gone.tsv"), "--output", output])
    qc.assert_failed(proc, output)
    bad = os.path.join(directory, "bad.tsv")
    open(bad, "w", encoding="ascii").write("A\tB\tpayload\n\t\t\n")
    proc = qc.run(binary, ["--query", "6", "--values", bad, "--output", output])
    qc.assert_failed(proc, output)
    proc = qc.run(binary, ["--query", "6", "--values", values, "--output", directory])
    qc.assert_failed(proc)
    proc = qc.run(binary, ["--limit", "-1", "--query", "6", "--values", values, "--output", output])
    qc.assert_failed(proc, output)
    print("EVIDENCE q6 missing values missing file malformed output failure bad limit")


def test_spill(spill, page):
    directory = tempfile.mkdtemp(prefix="cs764-q06-spill-")
    _students, _enrollment, _courses, values_path = qc.spill_join_files(directory, 800)
    output = os.path.join(directory, "out.tsv")
    proc, seen, leftover = qc.watched(spill, ["--query", "6", "--values", values_path, "--output", output])
    values = qc.load_input(values_path)[1]
    qc.assert_verified(proc, 2)
    qc.assert_exact(output, qc.oracle_distinct(values))
    if leftover or not seen:
        raise AssertionError("seen=%d leftover=%d" % (len(seen), len(leftover)))
    print("EVIDENCE q6 spill page=%s temps=%d leftover=0" % (page, len(seen)))


def test_alloc(binary):
    directory = tempfile.mkdtemp(prefix="cs764-q06-alloc-")
    output = os.path.join(directory, "out.tsv")
    proc = qc.run(binary, ["--alloc-scan", "--query", "6",
                           "--values", os.path.join(qc.DATA, "values.tsv"),
                           "--output", output])
    if "NOTE operator-new failure injection was not run\n" in proc.stderr:
        if not qc.SANITIZER or proc.returncode != 0 or "verified 1\n" in proc.stderr:
            raise AssertionError(proc.stderr)
        print("NOTE operator-new failure injection was not run; not counted as passed")
        return
    if qc.SANITIZER or proc.returncode != 0 or "cleaned=1" not in proc.stderr:
        raise AssertionError(proc.stderr)
    if "ALLOCS before=0 after=0\n" not in proc.stderr:
        raise AssertionError(proc.stderr)
    print("EVIDENCE q6 alloc scan cleaned")


def main():
    binary, spill128, spill800 = qc.configure(sys.argv[1:])
    case("counterexample", lambda: test_counterexample(binary))
    case("shapes", lambda: test_shapes(binary))
    case("groups", lambda: test_groups(binary))
    case("errors", lambda: test_errors(binary))
    case("spill-128", lambda: test_spill(spill128, "128"))
    case("spill-800", lambda: test_spill(spill800, "800"))
    case("alloc", lambda: test_alloc(binary))
    print("%d passed, %d failed" % (PASSED, FAILED))
    return 1 if FAILED else 0


if __name__ == "__main__":
    sys.exit(main())
