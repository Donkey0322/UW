#!/usr/bin/env python3
"""Q4 two inner joins. The id join is sorted again on enrollment.no."""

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


def run_case(binary, students, enrollment, courses):
    directory = tempfile.mkdtemp(prefix="cs764-q04-")
    student_path = os.path.join(directory, "students.tsv")
    enrolled_path = os.path.join(directory, "enrollment.tsv")
    course_path = os.path.join(directory, "courses.tsv")
    qc.write_tsv(student_path, "id\tname\tyear", students)
    qc.write_tsv(enrolled_path, "id\tno\tgrade", enrollment)
    qc.write_tsv(course_path, "no\tname", courses)
    output = os.path.join(directory, "out.tsv")
    proc = qc.run(binary, ["--query", "4", "--students", student_path,
                           "--enrollment", enrolled_path, "--courses", course_path,
                           "--output", output])
    qc.assert_verified(proc, 6)
    expected = qc.oracle_courses(students, enrollment, courses)
    qc.assert_bag(output, expected)
    return expected


def test_demo(binary):
    directory = tempfile.mkdtemp(prefix="cs764-q04-demo-")
    output = os.path.join(directory, "out.tsv")
    proc = qc.run(binary, ["--query", "4",
                           "--students", os.path.join(qc.DATA, "students.tsv"),
                           "--enrollment", os.path.join(qc.DATA, "enrollment.tsv"),
                           "--courses", os.path.join(qc.DATA, "courses.tsv"),
                           "--output", output])
    students = qc.load_input(os.path.join(qc.DATA, "students.tsv"))[1]
    enrollment = qc.load_input(os.path.join(qc.DATA, "enrollment.tsv"))[1]
    courses = qc.load_input(os.path.join(qc.DATA, "courses.tsv"))[1]
    qc.assert_verified(proc, 6)
    qc.assert_bag(output, qc.oracle_courses(students, enrollment, courses))
    print("EVIDENCE q4 demo rows=%d" % len(qc.load_output(output)))


def test_resort_and_multiplicity(binary):
    # Student ids ascend while course numbers the enrollment points at descend.
    students = [["1", "Ann", "junior"], ["1", "Ann2", "junior"], ["2", "Bob", "senior"]]
    enrollment = [["2", "10", "A"], ["1", "30", "B"], ["1", "20", "C"], ["1", "30", "B"]]
    courses = [["30", "db"], ["10", "compilers"], ["20", "os"], ["30", "db-lab"], [None, "none"]]
    expected = run_case(binary, students, enrollment, courses)
    # id 1 has two student rows and three enrollment rows, two of which are no 30.
    # no 30 matches two courses, no 20 matches one: each student-1 row contributes 2*2 + 1 = 5.
    # Two student-1 rows: 10. Bob/10 matches one course. Total 11.
    if len(expected) != 11:
        raise AssertionError(len(expected))
    run_case(binary, list(reversed(students)), list(reversed(enrollment)), list(reversed(courses)))
    shuffled = list(enrollment)
    random.Random(9).shuffle(shuffled)
    run_case(binary, students, shuffled, courses)
    print("EVIDENCE q4 resorted course key multiplicity=11")


def test_missing_course(binary):
    students = [["1", "Ann", "junior"]]
    enrollment = [["1", "99", "A"], ["1", None, "B"]]
    courses = [["10", "compilers"], [None, "mystery"]]
    expected = run_case(binary, students, enrollment, courses)
    if expected:
        raise AssertionError(expected)
    run_case(binary, [], [], [])
    run_case(binary, [["1", "Ann", "junior"]], [["1", "10", "A"]], [])
    print("EVIDENCE q4 missing course and NULL no produce no row")


def test_errors(binary):
    directory = tempfile.mkdtemp(prefix="cs764-q04-err-")
    output = os.path.join(directory, "out.tsv")
    students = os.path.join(directory, "students.tsv")
    qc.write_tsv(students, "id\tname\tyear", [["1", "Ann", "junior"]])
    proc = qc.run(binary, ["--query", "4", "--students", students,
                           "--enrollment", students, "--output", output])
    qc.assert_failed(proc, output)
    proc = qc.run(binary, ["--query", "4", "--students", students, "--enrollment", students,
                           "--courses", os.path.join(directory, "gone.tsv"), "--output", output])
    qc.assert_failed(proc, output)
    bad = os.path.join(directory, "bad.tsv")
    open(bad, "w", encoding="ascii").write("no\tname\n764\n")
    proc = qc.run(binary, ["--query", "4", "--students", students, "--enrollment", students,
                           "--courses", bad, "--output", output])
    qc.assert_failed(proc, output)
    proc = qc.run(binary, ["--query", "4", "--students", students, "--enrollment", students,
                           "--courses", students, "--output", directory, "--extra"])
    qc.assert_failed(proc)
    print("EVIDENCE q4 missing courses missing file malformed output failure")


def test_spill(spill, page):
    directory = tempfile.mkdtemp(prefix="cs764-q04-spill-")
    students_path, enrollment_path, courses_path, _values = qc.spill_join_files(directory, 800)
    output = os.path.join(directory, "out.tsv")
    proc, seen, leftover = qc.watched(spill, [
        "--query", "4", "--students", students_path, "--enrollment", enrollment_path,
        "--courses", courses_path, "--output", output,
    ])
    students = qc.load_input(students_path)[1]
    enrollment = qc.load_input(enrollment_path)[1]
    courses = qc.load_input(courses_path)[1]
    qc.assert_verified(proc, 6)
    qc.assert_bag(output, qc.oracle_courses(students, enrollment, courses))
    if leftover or not seen:
        raise AssertionError("seen=%d leftover=%d" % (len(seen), len(leftover)))
    print("EVIDENCE q4 spill page=%s temps=%d leftover=0" % (page, len(seen)))


def test_long_name(binary, label):
    # Two student rows share an id. The second name is long enough that a
    # 4096-byte join spills while forecasting the next left row.
    long_name = "z" * 600
    students = [["1", "short", "junior"], ["1", long_name, "junior"]]

    def enrollment(count):
        return [["1", str(i + 1), "A"] for i in range(count)]

    def courses(count):
        return [[str(i + 1), "c%d" % (i + 1)] for i in range(count)]

    short = run_case(binary, students, enrollment(16), courses(16))
    if len(short) != 32:
        raise AssertionError("16 enrollments produced %d" % len(short))
    long = run_case(binary, students, enrollment(17), courses(17))
    if len(long) != 34:
        raise AssertionError("17 enrollments produced %d" % len(long))
    print("EVIDENCE q4 long-name %s rows16=%d rows17=%d" % (label, len(short), len(long)))


def test_alloc(binary):
    directory = tempfile.mkdtemp(prefix="cs764-q04-alloc-")
    output = os.path.join(directory, "out.tsv")
    proc = qc.run(binary, ["--alloc-scan", "--query", "4",
                           "--students", os.path.join(qc.DATA, "students.tsv"),
                           "--enrollment", os.path.join(qc.DATA, "enrollment.tsv"),
                           "--courses", os.path.join(qc.DATA, "courses.tsv"),
                           "--output", output])
    if "NOTE operator-new failure injection was not run\n" in proc.stderr:
        if not qc.SANITIZER or proc.returncode != 0:
            raise AssertionError(proc.stderr)
        print("NOTE operator-new failure injection was not run; not counted as passed")
        return
    if qc.SANITIZER or proc.returncode != 0 or "cleaned=1" not in proc.stderr:
        raise AssertionError(proc.stderr)
    if "ALLOCS before=0 after=0\n" not in proc.stderr or "verified 1\n" in proc.stderr:
        raise AssertionError(proc.stderr)
    print("EVIDENCE q4 alloc scan cleaned")


def main():
    binary, spill128, spill800 = qc.configure(sys.argv[1:])
    case("demo", lambda: test_demo(binary))
    case("resort", lambda: test_resort_and_multiplicity(binary))
    case("missing", lambda: test_missing_course(binary))
    case("errors", lambda: test_errors(binary))
    case("spill-128", lambda: test_spill(spill128, "128"))
    case("long-name", lambda: test_long_name(binary, "default"))
    case("long-name-128", lambda: test_long_name(spill128, "4096/128"))
    case("spill-800", lambda: test_spill(spill800, "800"))
    case("alloc", lambda: test_alloc(binary))
    print("%d passed, %d failed" % (PASSED, FAILED))
    return 1 if FAILED else 0


if __name__ == "__main__":
    sys.exit(main())
