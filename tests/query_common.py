"""Shared runner and oracles for the six query plans.

Oracles read the original TSV rows. They do not call the engine, and they
do not use a fingerprint as the expected result.
"""

import os
import random
import subprocess
import sys
import tempfile
import threading
import time
from collections import Counter

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DATA = os.path.join(ROOT, "queries", "data")
SANITIZER = False


def configure(argv):
    global SANITIZER
    binary = None
    spill128 = None
    spill800 = None
    for arg in argv:
        if arg.startswith("--query-bin="):
            binary = arg.split("=", 1)[1]
        elif arg.startswith("--spill128="):
            spill128 = arg.split("=", 1)[1]
        elif arg.startswith("--spill800="):
            spill800 = arg.split("=", 1)[1]
        elif arg == "--sanitizer":
            SANITIZER = True
    if binary is None:
        subprocess.check_call(["make", "Query.exe"], cwd=ROOT)
        binary = os.path.join(ROOT, "Query.exe")
    if spill128 is None:
        spill128 = os.path.join(ROOT, "build", "query-m4096-p128", "Query.exe")
        subprocess.check_call(["make", "build/query-m4096-p128/Query.exe"], cwd=ROOT)
    if spill800 is None:
        spill800 = os.path.join(ROOT, "build", "query-m4096-p800", "Query.exe")
        subprocess.check_call(["make", "build/query-m4096-p800/Query.exe"], cwd=ROOT)
    return binary, spill128, spill800


def run(binary, args, timeout=180):
    return subprocess.run(
        [binary] + args,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        universal_newlines=True,
        timeout=timeout,
    )


def parse_line(line):
    return [None if cell == "\\N" else cell for cell in line.split("\t")]


def load_input(path):
    lines = open(path, "r", encoding="ascii").read().splitlines()
    header = lines[0].split("\t")
    rows = [parse_line(line) for line in lines[1:] if line != ""]
    return header, rows


def load_output(path):
    if not os.path.exists(path):
        return []
    text = open(path, "r", encoding="ascii").read()
    if text == "":
        return []
    return [parse_line(line) for line in text.splitlines() if line != ""]


def write_tsv(path, header, rows):
    with open(path, "w", encoding="ascii", newline="\n") as handle:
        handle.write(header + "\n")
        for row in rows:
            handle.write("\t".join("\\N" if cell is None else cell for cell in row) + "\n")


def bag(rows):
    return Counter(tuple(row) for row in rows)


def group_key(value):
    if value is None:
        return (0, "")
    return (1, value)


def oracle_inner(students, enrollment):
    out = []
    for student in students:
        for enrolled in enrollment:
            if student[0] is not None and enrolled[0] is not None and student[0] == enrolled[0]:
                out.append(student + enrolled)
    return out


def oracle_filtered(students, enrollment):
    out = []
    for student in students:
        if student[2] != "junior":
            continue
        for enrolled in enrollment:
            if enrolled[2] != "D":
                continue
            if student[0] is not None and enrolled[0] is not None and student[0] == enrolled[0]:
                out.append(student + enrolled)
    return out


def oracle_left(students, enrollment, width):
    out = []
    for student in students:
        hits = []
        for enrolled in enrollment:
            if student[0] is not None and enrolled[0] is not None and student[0] == enrolled[0]:
                hits.append(student + enrolled)
        if hits:
            out.extend(hits)
        else:
            out.append(student + [None] * width)
    return out


def oracle_courses(students, enrollment, courses):
    pairs = oracle_inner(students, enrollment)
    out = []
    for pair in pairs:
        for course in courses:
            if pair[4] is not None and course[0] is not None and pair[4] == course[0]:
                out.append(pair + course)
    return out


def oracle_count(values):
    counts = {}
    for row in values:
        group = row[1]
        counts.setdefault(group, 0)
        if row[0] is not None:
            counts[group] += 1
    return [[group, str(counts[group])] for group in sorted(counts, key=group_key)]


def oracle_distinct(values):
    groups = {}
    for row in values:
        group = row[1]
        groups.setdefault(group, set())
        if row[0] is not None:
            groups[group].add(row[0])
    return [[group, str(len(groups[group]))] for group in sorted(groups, key=group_key)]


def assert_verified(proc, checks):
    text = proc.stderr
    if proc.returncode != 0:
        raise AssertionError(text)
    # Existing TRACE macros print to stdout. The query result is the file.
    if "verified 1\n" not in text:
        raise AssertionError(text)
    if "checks %d\n" % checks not in text:
        raise AssertionError(text)
    if "input-verified 0\n" not in text:
        raise AssertionError(text)


def assert_bag(path, expected):
    got = load_output(path)
    if bag(got) != bag(expected):
        raise AssertionError("got %s\nexpected %s" % (got, expected))
    raw = open(path, "r", encoding="ascii").read()
    if "verified" in raw or "error:" in raw:
        raise AssertionError(raw)


def assert_exact(path, expected):
    got = load_output(path)
    if got != expected:
        raise AssertionError("got %s\nexpected %s" % (got, expected))
    groups = [row[0] for row in got]
    if len(groups) != len(set(tuple([group]) for group in groups)):
        raise AssertionError(got)
    ordered = sorted(groups, key=group_key)
    if groups != ordered:
        raise AssertionError(got)
    raw = open(path, "r", encoding="ascii").read()
    if "verified" in raw or "error:" in raw:
        raise AssertionError(raw)


def assert_failed(proc, path=None):
    if proc.returncode == 0 or "verified 1\n" in proc.stderr:
        raise AssertionError(proc.stderr)
    if path is not None and os.path.exists(path):
        raw = open(path, "r", encoding="ascii").read()
        if "verified" in raw or "error:" in raw:
            raise AssertionError(raw)


def temp_names():
    found = set()
    for name in os.listdir("/tmp"):
        if name.startswith("cs764-exsort-") or name.startswith("cs764-join-"):
            found.add(name)
    return found


def watched(binary, args):
    before = temp_names()
    seen = set()
    stop = threading.Event()

    def poll():
        while not stop.is_set():
            seen.update(temp_names())
            time.sleep(0.002)

    thread = threading.Thread(target=poll)
    thread.start()
    proc = run(binary, args)
    stop.set()
    thread.join()
    leftover = temp_names() - before
    return proc, seen - before, leftover


def fat(prefix, index):
    return "%s-%04d-%s" % (prefix, index, "x" * 64)


def spill_join_files(directory, count):
    students = []
    enrollment = []
    courses = []
    values = []
    for index in range(count):
        ident = "%04d" % index
        year = "junior" if index % 2 == 0 else "senior"
        grade = "D" if index % 3 == 0 else "A"
        students.append([ident, fat("s", index), year])
        enrollment.append([ident, "%04d" % (count - 1 - index), grade])
        courses.append(["%04d" % index, fat("c", index)])
        payload = fat("p", index)
        if index == 0:
            values.append([None, "big", payload])
        elif index < 400:
            values.append(["v%d" % (index % 5), "big", payload])
        elif index == 400:
            values.append([None, "empty", payload])
        else:
            values.append(["%04d" % index, "s%03d" % (index % 40), payload])
    values.append(["01", "mix", "p"])
    values.append(["1", "mix", "q"])
    students_path = os.path.join(directory, "students.tsv")
    enrollment_path = os.path.join(directory, "enrollment.tsv")
    courses_path = os.path.join(directory, "courses.tsv")
    values_path = os.path.join(directory, "values.tsv")
    write_tsv(students_path, "id\tname\tyear", students)
    write_tsv(enrollment_path, "id\tno\tgrade", enrollment)
    write_tsv(courses_path, "no\tname", courses)
    write_tsv(values_path, "A\tB\tpayload", values)
    return students_path, enrollment_path, courses_path, values_path
