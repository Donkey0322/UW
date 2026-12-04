#!/usr/bin/env python3
"""Independent TSV oracle for multi-column in-memory sort.

NULL sorts before every string. Other values compare as strings. Equal keys
may stay in either order except in the explicit stability case. The multiset
of full rows, not only the sort keys, must match.
"""

import collections
import os
import subprocess
import sys
import tempfile


def run(binary, args):
    proc = subprocess.run(
        [binary] + args,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        universal_newlines=True,
    )
    return proc.returncode, proc.stdout, proc.stderr


def parse_rows(text):
    rows = []
    if text == "":
        return rows
    body = text.replace("\r\n", "\n").replace("\r", "\n")
    if body.endswith("\n"):
        body = body[:-1]
    for line in body.split("\n"):
        fields = []
        for raw in line.split("\t"):
            fields.append(None if raw == r"\N" else raw)
        rows.append(tuple(fields))
    return rows


def key_of(row, keys):
    out = []
    for index in keys:
        value = row[index]
        # NULL is before every string. Strings are not compared numerically.
        out.append((0, "") if value is None else (1, value))
    return tuple(out)


def assert_sorted_multiset(got, expected, keys):
    if collections.Counter(got) != collections.Counter(expected):
        raise AssertionError("row multiset mismatch\ngot %r\nexpected %r" % (got, expected))
    for left, right in zip(got, got[1:]):
        if key_of(left, keys) > key_of(right, keys):
            raise AssertionError("keys out of order: %r then %r" % (left, right))


def write_table(directory, name, text):
    path = os.path.join(directory, name)
    with open(path, "wb") as handle:
        handle.write(text.encode("utf-8"))
    return path


def sort_tsv(binary, directory, text, keys):
    source = write_table(directory, "in.tsv", text)
    target = os.path.join(directory, "out.tsv")
    code, stdout, stderr = run(
        binary,
        ["--tsv", "--input", source, "--output", target, "--keys", keys],
    )
    if code != 0:
        raise AssertionError("exit %s\n%s" % (code, stderr))
    with open(target, "rb") as handle:
        raw = handle.read()
    return parse_rows(raw.decode("utf-8")), stderr, os.path.getsize(target)


def expect_failure(binary, directory, text, keys, needle):
    source = write_table(directory, "bad.tsv", text)
    target = os.path.join(directory, "bad-out.tsv")
    code, stdout, stderr = run(
        binary,
        ["--tsv", "--input", source, "--output", target, "--keys", keys],
    )
    if code == 0:
        raise AssertionError("expected failure, stderr %r" % stderr)
    if needle not in stderr:
        raise AssertionError("stderr missing %r: %r" % (needle, stderr))


def case_students_single(binary, directory):
    text = (
        "id\tname\tyear\n"
        "1007\tGus\tsenior\n"
        "1003\tCat\tjunior\n"
        "1001\tAnn\tjunior\n"
        "1005\tEve\tjunior\n"
        "1002\tBob\tsenior\n"
        "1004\tDan\tsophomore\n"
        "1011\tAnna\tsenior\n"
        "\\N\tKim\tjunior\n"
    )
    expected = parse_rows(
        "\\N\tKim\tjunior\n"
        "1001\tAnn\tjunior\n"
        "1002\tBob\tsenior\n"
        "1003\tCat\tjunior\n"
        "1004\tDan\tsophomore\n"
        "1005\tEve\tjunior\n"
        "1007\tGus\tsenior\n"
        "1011\tAnna\tsenior\n"
    )
    got, stderr, _ = sort_tsv(binary, directory, text, "0")
    assert_sorted_multiset(got, expected, [0])
    if "sort-stats " not in stderr:
        raise AssertionError("missing sort stats")


def case_students_compound(binary, directory):
    text = (
        "id\tname\tyear\n"
        "1007\tGus\tsenior\n"
        "1003\tCat\tjunior\n"
        "1001\tAnn\tjunior\n"
        "1005\tEve\tjunior\n"
        "1002\tBob\tsenior\n"
        "1004\tDan\tsophomore\n"
        "1011\tAnna\tsenior\n"
        "\\N\tKim\tjunior\n"
    )
    got, _, _ = sort_tsv(binary, directory, text, "2,1")
    expected = parse_rows(text)[0:]  # header already dropped by parse of data? 
    # text includes the header. parse_rows would treat the header as a row.
    data = parse_rows(text.split("\n", 1)[1])
    assert_sorted_multiset(got, data, [2, 1])


def case_stable_ties(binary, directory):
    text = "k\tother\nk\ta\nm\tb\nk\tc\n"
    got, _, _ = sort_tsv(binary, directory, text, "0")
    expected = parse_rows("k\ta\nk\tc\nm\tb\n")
    if got != expected:
        raise AssertionError("stable order mismatch %r" % (got,))


def case_nulls_and_duplicates(binary, directory):
    text = (
        "a\tb\n"
        "\\N\tx\n"
        "b\t\\N\n"
        "\\N\tx\n"
        "a\tmiddle\n"
        "b\t\\N\n"
    )
    data = parse_rows(text.split("\n", 1)[1])
    got, _, _ = sort_tsv(binary, directory, text, "0,1")
    assert_sorted_multiset(got, data, [0, 1])
    if collections.Counter(got)[("\\N", "x") if False else (None, "x")] != 2:
        raise AssertionError("duplicate NULL key was not kept: %r" % (got,))


def case_long_prefix_and_space(binary, directory):
    left = "a" * 300
    right = ("a" * 299) + "b"
    text = "name\tnote\n%s\thello world\n%s\thello world\n" % (right, left)
    data = parse_rows(text.split("\n", 1)[1])
    got, _, _ = sort_tsv(binary, directory, text, "0")
    assert_sorted_multiset(got, data, [0])
    if got[0][0] != left or got[1][0] != right:
        raise AssertionError("common prefix order mismatch %r" % (got,))
    if got[0][1] != "hello world":
        raise AssertionError("space in a non-key field was lost")


def case_empty_and_single(binary, directory):
    _, _, size = sort_tsv(binary, directory, "a\tb\n", "0")
    if size != 0:
        raise AssertionError("empty table wrote %d bytes" % size)
    got, _, _ = sort_tsv(binary, directory, "a\tb\nonly\trow\n", "1")
    if got != [("only", "row")]:
        raise AssertionError("single row mismatch %r" % (got,))


def case_crlf(binary, directory):
    text = "a\tb\r\n\\N\tz\r\nm\ty\r\n"
    data = parse_rows(text.split("\n", 1)[1] if False else "\\N\tz\r\nm\ty\r\n")
    got, _, _ = sort_tsv(binary, directory, text, "0")
    assert_sorted_multiset(got, data, [0])


def case_errors(binary, directory):
    expect_failure(binary, directory, "a\tb\n1\t2\t3\n", "0", "tsv format error")
    expect_failure(binary, directory, "a\tb\n1\t2\n", "4", "invalid sort key")
    expect_failure(binary, directory, "a\tb\n1\t\n", "0", "tsv format error")


def main():
    if len(sys.argv) != 2:
        raise SystemExit("usage: test_tsv_sort.py BINARY")
    binary = sys.argv[1]
    cases = [
        case_students_single,
        case_students_compound,
        case_stable_ties,
        case_nulls_and_duplicates,
        case_long_prefix_and_space,
        case_empty_and_single,
        case_crlf,
        case_errors,
    ]
    failed = 0
    for function in cases:
        try:
            with tempfile.TemporaryDirectory() as directory:
                function(binary, directory)
            print("PASS", function.__name__)
        except Exception as error:
            failed += 1
            print("FAIL", function.__name__ + ":", error)
    print("summary cases=%d failed=%d" % (len(cases), failed))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
