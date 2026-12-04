#!/usr/bin/env python3
"""Q2 filters year EQ junior and grade EQ D, then joins on id."""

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


def run_case(binary, students, enrollment):
    directory = tempfile.mkdtemp(prefix="cs764-q02-")
    student_path = os.path.join(directory, "students.tsv")
    enrolled_path = os.path.join(directory, "enrollment.tsv")
    qc.write_tsv(student_path, "id\tname\tyear", students)
    qc.write_tsv(enrolled_path, "id\tno\tgrade", enrollment)
    output = os.path.join(directory, "out.tsv")
    proc = qc.run(binary, ["--query", "2", "--students", student_path,
                           "--enrollment", enrolled_path, "--output", output])
    qc.assert_verified(proc, 5)
    qc.assert_bag(output, qc.oracle_filtered(students, enrollment))


def test_demo(binary):
    directory = tempfile.mkdtemp(prefix="cs764-q02-demo-")
    output = os.path.join(directory, "out.tsv")
    proc = qc.run(binary, ["--query", "2",
                           "--students", os.path.join(qc.DATA, "students.tsv"),
                           "--enrollment", os.path.join(qc.DATA, "enrollment.tsv"),
                           "--output", output])
    students = qc.load_input(os.path.join(qc.DATA, "students.tsv"))[1]
    enrollment = qc.load_input(os.path.join(qc.DATA, "enrollment.tsv"))[1]
    qc.assert_verified(proc, 5)
    qc.assert_bag(output, qc.oracle_filtered(students, enrollment))
    print("EVIDENCE q2 demo rows=%d" % len(qc.load_output(output)))


def test_literals(binary):
    students = [
        ["1", "Ann", "junior"],
        ["2", "Rex", "juniorX"],
        ["3", "Bea", "Junior"],
        ["4", "Nia", None],
        ["5", "Sam", "junior"],
    ]
    enrollment = [
        ["1", "10", "D"],
        ["1", "11", "D+"],
        ["1", "12", "d"],
        ["5", "13", None],
        ["2", "14", "D"],
        ["3", "15", "D"],
        ["4", "16", "D"],
    ]
    expected = qc.oracle_filtered(students, enrollment)
    if expected != [["1", "Ann", "junior", "1", "10", "D"]]:
        raise AssertionError(expected)
    run_case(binary, students, enrollment)
    run_case(binary, [], [])
    run_case(binary, [["1", "Ann", "senior"]], [["1", "10", "D"]])
    print("EVIDENCE q2 rejects juniorX D+ case and NULL")


def test_order_duplicates(binary):
    students = [["2", "Bea", "junior"], ["1", "Ann", "junior"], ["1", "Ann", "junior"]]
    enrollment = [["1", "20", "D"], ["1", "10", "D"], ["2", "30", "A"]]
    run_case(binary, list(reversed(students)), list(reversed(enrollment)))
    shuffled = list(students)
    random.Random(3).shuffle(shuffled)
    run_case(binary, shuffled, enrollment)
    if len(qc.oracle_filtered(students, enrollment)) != 4:
        raise AssertionError(qc.oracle_filtered(students, enrollment))
    print("EVIDENCE q2 duplicate junior id pairs=4")


def test_errors(binary):
    directory = tempfile.mkdtemp(prefix="cs764-q02-err-")
    output = os.path.join(directory, "out.tsv")
    students = os.path.join(directory, "students.tsv")
    qc.write_tsv(students, "id\tname\tyear", [["1", "Ann", "junior"]])
    proc = qc.run(binary, ["--query", "8", "--students", students, "--enrollment", students, "--output", output])
    qc.assert_failed(proc, output)
    proc = qc.run(binary, ["--query", "2", "--enrollment", students, "--output", output])
    qc.assert_failed(proc)
    proc = qc.run(binary, ["--query", "2", "--students", os.path.join(directory, "gone.tsv"),
                           "--enrollment", students, "--output", output])
    qc.assert_failed(proc, output)
    bad = os.path.join(directory, "bad.tsv")
    open(bad, "w", encoding="ascii").write("id\tno\tgrade\n\n")
    proc = qc.run(binary, ["--query", "2", "--students", students, "--enrollment", bad, "--output", output])
    qc.assert_failed(proc, output)
    proc = qc.run(binary, ["--query", "2", "--students", students, "--enrollment", students, "--output", directory])
    qc.assert_failed(proc)
    print("EVIDENCE q2 invalid query missing input missing file malformed output failure")


def test_spill(spill, page):
    directory = tempfile.mkdtemp(prefix="cs764-q02-spill-")
    students_path, enrollment_path, _courses, _values = qc.spill_join_files(directory, 800)
    output = os.path.join(directory, "out.tsv")
    proc, seen, leftover = qc.watched(spill, [
        "--query", "2", "--students", students_path, "--enrollment", enrollment_path, "--output", output,
    ])
    students = qc.load_input(students_path)[1]
    enrollment = qc.load_input(enrollment_path)[1]
    qc.assert_verified(proc, 5)
    qc.assert_bag(output, qc.oracle_filtered(students, enrollment))
    if leftover or not seen:
        raise AssertionError("seen=%d leftover=%d" % (len(seen), len(leftover)))
    print("EVIDENCE q2 spill page=%s temps=%d leftover=0" % (page, len(seen)))


def test_early(spill):
    directory = tempfile.mkdtemp(prefix="cs764-q02-early-")
    students, enrollment, _courses, _values = qc.spill_join_files(directory, 800)
    output = os.path.join(directory, "out.tsv")
    proc, seen, leftover = qc.watched(spill, [
        "--query", "2", "--students", students, "--enrollment", enrollment,
        "--output", output, "--limit", "0",
    ])
    if proc.returncode != 0 or "stopped early\n" not in proc.stderr or "verified 1\n" in proc.stderr:
        raise AssertionError(proc.stderr[-400:])
    if leftover:
        raise AssertionError(sorted(leftover))
    print("EVIDENCE q2 limit 0 temps=%d leftover=0" % len(seen))


def main():
    binary, spill128, spill800 = qc.configure(sys.argv[1:])
    case("demo", lambda: test_demo(binary))
    case("literals", lambda: test_literals(binary))
    case("order-duplicates", lambda: test_order_duplicates(binary))
    case("errors", lambda: test_errors(binary))
    case("early", lambda: test_early(spill128))
    case("spill-128", lambda: test_spill(spill128, "128"))
    case("spill-800", lambda: test_spill(spill800, "800"))
    print("%d passed, %d failed" % (PASSED, FAILED))
    return 1 if FAILED else 0


if __name__ == "__main__":
    sys.exit(main())
