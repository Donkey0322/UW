#!/usr/bin/env python3
"""Q3 left outer join on id. Unmatched students keep NULL enrollment columns."""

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
    directory = tempfile.mkdtemp(prefix="cs764-q03-")
    student_path = os.path.join(directory, "students.tsv")
    enrolled_path = os.path.join(directory, "enrollment.tsv")
    qc.write_tsv(student_path, "id\tname\tyear", students)
    qc.write_tsv(enrolled_path, "id\tno\tgrade", enrollment)
    output = os.path.join(directory, "out.tsv")
    proc = qc.run(binary, ["--query", "3", "--students", student_path,
                           "--enrollment", enrolled_path, "--output", output])
    qc.assert_verified(proc, 3)
    expected = qc.oracle_left(students, enrollment, 3)
    qc.assert_bag(output, expected)
    return expected


def test_demo(binary):
    directory = tempfile.mkdtemp(prefix="cs764-q03-demo-")
    output = os.path.join(directory, "out.tsv")
    proc = qc.run(binary, ["--query", "3",
                           "--students", os.path.join(qc.DATA, "students.tsv"),
                           "--enrollment", os.path.join(qc.DATA, "enrollment.tsv"),
                           "--output", output])
    students = qc.load_input(os.path.join(qc.DATA, "students.tsv"))[1]
    enrollment = qc.load_input(os.path.join(qc.DATA, "enrollment.tsv"))[1]
    qc.assert_verified(proc, 3)
    qc.assert_bag(output, qc.oracle_left(students, enrollment, 3))
    print("EVIDENCE q3 demo rows=%d" % len(qc.load_output(output)))


def test_padding(binary):
    students = [[None, "Kim", "junior"], ["0", "Amy", "senior"], ["9", "Zoe", "junior"]]
    enrollment = [["5", "764", "A"], ["5", "537", "D"]]
    expected = run_case(binary, students, enrollment)
    pads = [row for row in expected if row[3] is None and row[4] is None and row[5] is None]
    if len(pads) != 3 or len(expected) != 3:
        raise AssertionError(expected)
    run_case(binary, [], [])
    run_case(binary, [["1", "Ann", "junior"]], [])
    run_case(binary, [], [["1", "764", "A"]])
    print("EVIDENCE q3 null pad unmatched ends and empty sides")


def test_duplicates(binary):
    students = [["1", "Ann", "junior"], ["1", "Ana", "junior"], ["2", "Bob", "senior"]]
    enrollment = [["1", "10", "A"], ["1", "20", "D"]]
    expected = qc.oracle_left(students, enrollment, 3)
    # Two left rows times two right rows, plus unmatched Bob.
    if len(expected) != 5:
        raise AssertionError(expected)
    run_case(binary, list(reversed(students)), list(reversed(enrollment)))
    shuffled = list(students)
    random.Random(4).shuffle(shuffled)
    run_case(binary, shuffled, enrollment)
    print("EVIDENCE q3 duplicate id pairs=4 plus unmatched")


def test_errors(binary):
    directory = tempfile.mkdtemp(prefix="cs764-q03-err-")
    output = os.path.join(directory, "out.tsv")
    students = os.path.join(directory, "students.tsv")
    qc.write_tsv(students, "id\tname\tyear", [["1", "Ann", "junior"]])
    proc = qc.run(binary, ["--query", "3", "--students", students, "--enrollment", students, "--not-output", output])
    qc.assert_failed(proc)
    proc = qc.run(binary, ["--query", "3", "--students", students, "--output", output])
    qc.assert_failed(proc)
    proc = qc.run(binary, ["--query", "3", "--students", students,
                           "--enrollment", os.path.join(directory, "gone.tsv"), "--output", output])
    qc.assert_failed(proc, output)
    bad = os.path.join(directory, "bad.tsv")
    open(bad, "w", encoding="ascii").write("id\tname\tyear\n1\tAnn\n")
    proc = qc.run(binary, ["--query", "3", "--students", bad, "--enrollment", students, "--output", output])
    qc.assert_failed(proc, output)
    proc = qc.run(binary, ["--query", "3", "--students", students, "--enrollment", students, "--output", directory])
    qc.assert_failed(proc)
    print("EVIDENCE q3 bad argument missing input missing file malformed output failure")


def test_spill(spill, page):
    directory = tempfile.mkdtemp(prefix="cs764-q03-spill-")
    students_path, enrollment_path, _courses, _values = qc.spill_join_files(directory, 800)
    # Drop the last enrollment id so that student remains unmatched.
    _header, enrollment = qc.load_input(enrollment_path)
    enrollment = [row for row in enrollment if row[0] != "0799"]
    qc.write_tsv(enrollment_path, "id\tno\tgrade", enrollment)
    output = os.path.join(directory, "out.tsv")
    proc, seen, leftover = qc.watched(spill, [
        "--query", "3", "--students", students_path, "--enrollment", enrollment_path, "--output", output,
    ])
    students = qc.load_input(students_path)[1]
    qc.assert_verified(proc, 3)
    expected = qc.oracle_left(students, enrollment, 3)
    qc.assert_bag(output, expected)
    if ["0799", qc.fat("s", 799), "senior", None, None, None] not in expected:
        raise AssertionError("missing padded tail")
    if leftover or not seen:
        raise AssertionError("seen=%d leftover=%d" % (len(seen), len(leftover)))
    print("EVIDENCE q3 spill page=%s temps=%d leftover=0" % (page, len(seen)))


def main():
    binary, spill128, spill800 = qc.configure(sys.argv[1:])
    case("demo", lambda: test_demo(binary))
    case("padding", lambda: test_padding(binary))
    case("duplicates", lambda: test_duplicates(binary))
    case("errors", lambda: test_errors(binary))
    case("spill-128", lambda: test_spill(spill128, "128"))
    case("spill-800", lambda: test_spill(spill800, "800"))
    print("%d passed, %d failed" % (PASSED, FAILED))
    return 1 if FAILED else 0


if __name__ == "__main__":
    sys.exit(main())
