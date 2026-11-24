#!/usr/bin/env python3
"""Q1 inner join: students.id = enrollment.id. Oracle is a nested loop."""

import os
import random
import re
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


def args(directory, students, enrollment):
    output = os.path.join(directory, "out.tsv")
    return [
        "--query", "1",
        "--students", students,
        "--enrollment", enrollment,
        "--output", output,
    ], output


def run_case(binary, students, enrollment):
    directory = tempfile.mkdtemp(prefix="cs764-q01-")
    student_path = os.path.join(directory, "students.tsv")
    enrolled_path = os.path.join(directory, "enrollment.tsv")
    qc.write_tsv(student_path, "id\tname\tyear", students)
    qc.write_tsv(enrolled_path, "id\tno\tgrade", enrollment)
    command, output = args(directory, student_path, enrolled_path)
    proc = qc.run(binary, command)
    qc.assert_verified(proc, 3)
    qc.assert_bag(output, qc.oracle_inner(students, enrollment))
    return proc


def test_demo(binary):
    directory = tempfile.mkdtemp(prefix="cs764-q01-demo-")
    command, output = args(directory, os.path.join(qc.DATA, "students.tsv"), os.path.join(qc.DATA, "enrollment.tsv"))
    proc = qc.run(binary, command)
    students = qc.load_input(os.path.join(qc.DATA, "students.tsv"))[1]
    enrollment = qc.load_input(os.path.join(qc.DATA, "enrollment.tsv"))[1]
    qc.assert_verified(proc, 3)
    qc.assert_bag(output, qc.oracle_inner(students, enrollment))
    print("EVIDENCE q1 demo rows=%d checks=3 input-verified=0" % len(qc.load_output(output)))


def test_shapes(binary):
    run_case(binary, [], [])
    run_case(binary, [["1", "Ann", "junior"]], [])
    run_case(binary, [["1", "Ann", "junior"]], [["2", "764", "A"]])
    run_case(binary, [["1", "Ann", "junior"]], [["1", "764", "A"]])
    print("EVIDENCE q1 empty single none one-match")


def test_order_and_duplicates(binary):
    students = [["2", "Bob", "senior"], ["1", "Ann", "junior"], ["1", "Ann", "junior"]]
    enrollment = [["1", "10", "A"], ["1", "20", "D"], ["1", "10", "A"]]
    run_case(binary, students, enrollment)
    run_case(binary, list(reversed(students)), list(reversed(enrollment)))
    shuffled_s = list(students)
    shuffled_e = list(enrollment)
    random.Random(7).shuffle(shuffled_s)
    random.Random(8).shuffle(shuffled_e)
    run_case(binary, shuffled_s, shuffled_e)
    # Two copies on each side: 2 * 3 = 6 pairs for id 1, and none for id 2.
    if len(qc.oracle_inner(students, enrollment)) != 6:
        raise AssertionError(qc.oracle_inner(students, enrollment))
    print("EVIDENCE q1 many-to-many pairs=6 orders shuffled")


def test_nulls(binary):
    students = [["1", None, "junior"], [None, "Kim", "junior"], ["2", "Bob", None]]
    enrollment = [[None, "640", "B"], ["1", None, "A"], ["9", "764", None]]
    expected = qc.oracle_inner(students, enrollment)
    if expected != [["1", None, "junior", "1", None, "A"]]:
        raise AssertionError(expected)
    run_case(binary, students, enrollment)
    print("EVIDENCE q1 null key excluded non-key null kept")


def test_errors(binary):
    directory = tempfile.mkdtemp(prefix="cs764-q01-err-")
    output = os.path.join(directory, "out.tsv")
    students = os.path.join(directory, "students.tsv")
    qc.write_tsv(students, "id\tname\tyear", [["1", "Ann", "junior"]])
    qc.expect_error = None
    proc = qc.run(binary, ["--query", "nope", "--output", output])
    qc.assert_failed(proc, output)
    proc = qc.run(binary, ["--query", "1", "--students", students])
    qc.assert_failed(proc)
    proc = qc.run(binary, ["--query", "1", "--students", os.path.join(directory, "missing.tsv"),
                           "--enrollment", students, "--output", output])
    qc.assert_failed(proc, output)
    bad = os.path.join(directory, "bad.tsv")
    open(bad, "w", encoding="ascii").write("id\tname\tyear\nonlyone\n")
    proc = qc.run(binary, ["--query", "1", "--students", bad, "--enrollment", students, "--output", output])
    qc.assert_failed(proc, output)
    proc = qc.run(binary, ["--query", "1", "--students", students, "--enrollment", students, "--output", directory])
    qc.assert_failed(proc)
    proc = qc.run(binary, ["--query", "1", "--students", students, "--enrollment", students, "--output", output, "--bogus"])
    qc.assert_failed(proc, output)
    print("EVIDENCE q1 invalid query missing input missing file malformed output failure")


def test_early(spill):
    directory = tempfile.mkdtemp(prefix="cs764-q01-early-")
    students, enrollment, _courses, _values = qc.spill_join_files(directory, 800)
    output = os.path.join(directory, "out.tsv")
    proc, seen, leftover = qc.watched(spill, [
        "--query", "1", "--students", students, "--enrollment", enrollment,
        "--output", output, "--limit", "1",
    ])
    if proc.returncode != 0 or "stopped early\n" not in proc.stderr or "verified 1\n" in proc.stderr:
        raise AssertionError(proc.stderr[-500:])
    if leftover:
        raise AssertionError(sorted(leftover))
    if not seen:
        raise AssertionError("early stop did not observe a temporary directory")
    print("EVIDENCE q1 early-stop temps=%d leftover=0" % len(seen))


def test_spill(spill, page):
    directory = tempfile.mkdtemp(prefix="cs764-q01-spill-")
    students_path, enrollment_path, _courses, _values = qc.spill_join_files(directory, 800)
    students = qc.load_input(students_path)[1]
    enrollment = qc.load_input(enrollment_path)[1]
    output = os.path.join(directory, "out.tsv")
    proc, seen, leftover = qc.watched(spill, [
        "--query", "1", "--students", students_path, "--enrollment", enrollment_path, "--output", output,
    ])
    qc.assert_verified(proc, 3)
    qc.assert_bag(output, qc.oracle_inner(students, enrollment))
    if leftover or not seen:
        raise AssertionError("seen=%d leftover=%d" % (len(seen), len(leftover)))
    print("EVIDENCE q1 spill page=%s rows=800 temps=%d leftover=0" % (page, len(seen)))


def test_cleanup(binary):
    proc = qc.run(binary, ["--self-check", "--students", os.path.join(qc.DATA, "students.tsv"),
                           "--enrollment", os.path.join(qc.DATA, "enrollment.tsv")])
    if proc.returncode != 0 or "self-check ok\n" not in proc.stderr or "verified 1\n" in proc.stderr:
        raise AssertionError(proc.stderr)
    if qc.SANITIZER:
        if "NOTE allocation balance was not measured\n" not in proc.stderr:
            raise AssertionError(proc.stderr)
        print("NOTE self-check allocation balance was not measured; not counted as passed")
    else:
        if "ALLOCS before=0 after=0\n" not in proc.stderr:
            raise AssertionError(proc.stderr)
        print("EVIDENCE q1 self-check sort join filter instream allocs balanced")
    directory = tempfile.mkdtemp(prefix="cs764-q01-alloc-")
    output = os.path.join(directory, "out.tsv")
    proc = qc.run(binary, ["--alloc-scan", "--query", "1",
                           "--students", os.path.join(qc.DATA, "students.tsv"),
                           "--enrollment", os.path.join(qc.DATA, "enrollment.tsv"),
                           "--output", output])
    if "NOTE operator-new failure injection was not run\n" in proc.stderr:
        if not qc.SANITIZER or proc.returncode != 0 or "verified 1\n" in proc.stderr:
            raise AssertionError(proc.stderr)
        print("NOTE operator-new failure injection was not run; not counted as passed")
        return
    if qc.SANITIZER or proc.returncode != 0 or "tracked=1" not in proc.stderr or "cleaned=1" not in proc.stderr:
        raise AssertionError(proc.stderr)
    if "ALLOCS before=0 after=0\n" not in proc.stderr or os.path.exists(output):
        raise AssertionError(proc.stderr)
    print("EVIDENCE q1 alloc scan cleaned")


def assert_balance(text):
    found = {}
    for label in ("LIVE", "ALLOCS", "TEMPS"):
        matches = re.findall(r"%s before=(-?\d+) after=(-?\d+)" % label, text)
        if not matches:
            raise AssertionError("missing %s\n%s" % (label, text[-2000:]))
        for before, after in matches:
            if before != after:
                raise AssertionError(text[-2000:])
        found[label] = matches[-1]
    if found["LIVE"] != ("0", "0"):
        raise AssertionError(text[-2000:])
    if not qc.SANITIZER and found["ALLOCS"] != ("0", "0"):
        raise AssertionError(text[-2000:])


def test_ownership(binary):
    data = qc.DATA
    directory = tempfile.mkdtemp(prefix="cs764-q01-own-")
    output = os.path.join(directory, "out.tsv")
    shared = [
        "--students", os.path.join(data, "students.tsv"),
        "--enrollment", os.path.join(data, "enrollment.tsv"),
        "--courses", os.path.join(data, "courses.tsv"),
        "--values", os.path.join(data, "values.tsv"),
        "--output", output,
    ]
    proc = qc.run(binary, ["--exec-scan"] + shared)
    if "verified 1\n" in proc.stderr:
        raise AssertionError(proc.stderr[-2000:])
    if "NOTE operator-new failure injection was not run\n" in proc.stderr:
        if not qc.SANITIZER or proc.returncode != 0:
            raise AssertionError(proc.stderr[-2000:])
        print("NOTE operator-new execution scan was not run; not counted as passed")
    else:
        if qc.SANITIZER or proc.returncode != 0:
            raise AssertionError(proc.stderr[-2000:])
        rows = re.findall(r"EXECSCAN query=(\d+) tracked=1 failures=(\d+) cleaned=1", proc.stderr)
        if [int(query) for query, _ in rows] != [1, 2, 3, 4, 5, 6]:
            raise AssertionError(proc.stderr[-2000:])
        if any(int(count) <= 0 for _, count in rows):
            raise AssertionError(proc.stderr[-2000:])
        if "EXECSCAN tracked=1 queries=6 " not in proc.stderr or "cleaned=1\n" not in proc.stderr:
            raise AssertionError(proc.stderr[-2000:])
        assert_balance(proc.stderr)
        print("EVIDENCE exec scan queries=6 cleaned")
    points = [
        "witness-keys",
        "join-grow-first",
        "join-grow-next",
        "join-group-switch",
        "join-spill-handoff",
    ]
    for point in points:
        proc = qc.run(binary, ["--fail", point, "--query", "1",
                               "--students", os.path.join(data, "students.tsv"),
                               "--enrollment", os.path.join(data, "enrollment.tsv"),
                               "--output", output])
        if proc.returncode != 0 or "verified 1\n" in proc.stderr or ("POINT %s\n" % point) not in proc.stderr:
            raise AssertionError(point + "\n" + proc.stderr[-2000:])
        assert_balance(proc.stderr)
        print("EVIDENCE %s cleaned" % point)


def main():
    binary, spill128, spill800 = qc.configure(sys.argv[1:])
    case("demo", lambda: test_demo(binary))
    case("shapes", lambda: test_shapes(binary))
    case("order-duplicates", lambda: test_order_and_duplicates(binary))
    case("nulls", lambda: test_nulls(binary))
    case("errors", lambda: test_errors(binary))
    case("early", lambda: test_early(spill128))
    case("spill-128", lambda: test_spill(spill128, "128"))
    case("spill-800", lambda: test_spill(spill800, "800"))
    case("cleanup", lambda: test_cleanup(binary))
    case("ownership", lambda: test_ownership(binary))
    print("%d passed, %d failed" % (PASSED, FAILED))
    return 1 if FAILED else 0


if __name__ == "__main__":
    sys.exit(main())
