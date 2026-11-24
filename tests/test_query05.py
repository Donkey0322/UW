#!/usr/bin/env python3
"""Q5 count(A) group by B. Oracle counts non-NULL A per B."""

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
    directory = tempfile.mkdtemp(prefix="cs764-q05-")
    path = os.path.join(directory, "values.tsv")
    qc.write_tsv(path, "A\tB\tpayload", values)
    output = os.path.join(directory, "out.tsv")
    proc = qc.run(binary, ["--query", "5", "--values", path, "--output", output])
    qc.assert_verified(proc, 1)
    qc.assert_exact(output, qc.oracle_count(values))


def test_counterexample(binary):
    run_case(binary, COUNTEREXAMPLE)
    expected = qc.oracle_count(COUNTEREXAMPLE)
    if expected != [[None, "2"], ["g", "3"], ["h", "0"]]:
        raise AssertionError(expected)
    print("EVIDENCE q5 counterexample g=3 h=0 NULL=2")


def test_shapes(binary):
    run_case(binary, [])
    run_case(binary, [["only", "b", "p"]])
    run_case(binary, [[None, "b", "p"]])
    values = [["01", "b", "p"], ["1", "b", "q"], ["01", "c", "r"], [None, "c", "s"]]
    expected = qc.oracle_count(values)
    if expected != [["b", "2"], ["c", "1"]]:
        raise AssertionError(expected)
    run_case(binary, values)
    print("EVIDENCE q5 empty single all-null 01-versus-1")


def test_order_and_groups(binary):
    values = []
    for index in range(30):
        values.append(["a", "big", "p%d" % index])
    values.append([None, "big", "null"])
    for index in range(20):
        values.append(["v", "s%02d" % index, "p"])
        values.append(["v", "s%02d" % index, "q"])
    values.append(["same", "z", "one"])
    values.append(["same", "z", "two"])
    values.append(["other", None, "p"])
    shuffled = list(values)
    random.Random(11).shuffle(shuffled)
    run_case(binary, list(reversed(values)))
    run_case(binary, shuffled)
    expected = qc.oracle_count(values)
    if [row for row in expected if row[0] == "big"] != [["big", "30"]]:
        raise AssertionError(expected)
    if [row for row in expected if row[0] is None] != [[None, "1"]]:
        raise AssertionError(expected)
    print("EVIDENCE q5 big group 30 small groups 20 null group 1")


def test_errors(binary):
    directory = tempfile.mkdtemp(prefix="cs764-q05-err-")
    output = os.path.join(directory, "out.tsv")
    values = os.path.join(directory, "values.tsv")
    qc.write_tsv(values, "A\tB\tpayload", [["x", "g", "p"]])
    proc = qc.run(binary, ["--query", "5", "--output", output])
    qc.assert_failed(proc, output)
    proc = qc.run(binary, ["--query", "5", "--values", os.path.join(directory, "gone.tsv"), "--output", output])
    qc.assert_failed(proc, output)
    bad = os.path.join(directory, "bad.tsv")
    open(bad, "w", encoding="ascii").write("A\tB\tpayload\nx\tg\n")
    proc = qc.run(binary, ["--query", "5", "--values", bad, "--output", output])
    qc.assert_failed(proc, output)
    proc = qc.run(binary, ["--query", "0", "--values", values, "--output", output])
    qc.assert_failed(proc, output)
    proc = qc.run(binary, ["--query", "5", "--values", values, "--output", directory])
    qc.assert_failed(proc)
    print("EVIDENCE q5 missing values missing file malformed invalid query output failure")


def test_spill(spill, page):
    directory = tempfile.mkdtemp(prefix="cs764-q05-spill-")
    _students, _enrollment, _courses, values_path = qc.spill_join_files(directory, 800)
    output = os.path.join(directory, "out.tsv")
    proc, seen, leftover = qc.watched(spill, ["--query", "5", "--values", values_path, "--output", output])
    values = qc.load_input(values_path)[1]
    qc.assert_verified(proc, 1)
    qc.assert_exact(output, qc.oracle_count(values))
    if leftover or not seen:
        raise AssertionError("seen=%d leftover=%d" % (len(seen), len(leftover)))
    print("EVIDENCE q5 spill page=%s temps=%d leftover=0" % (page, len(seen)))


def main():
    binary, spill128, spill800 = qc.configure(sys.argv[1:])
    case("counterexample", lambda: test_counterexample(binary))
    case("shapes", lambda: test_shapes(binary))
    case("groups", lambda: test_order_and_groups(binary))
    case("errors", lambda: test_errors(binary))
    case("spill-128", lambda: test_spill(spill128, "128"))
    case("spill-800", lambda: test_spill(spill800, "800"))
    print("%d passed, %d failed" % (PASSED, FAILED))
    return 1 if FAILED else 0


if __name__ == "__main__":
    sys.exit(main())
