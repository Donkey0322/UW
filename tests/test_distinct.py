#!/usr/bin/env python3
"""DISTINCT checks against a Python oracle of full rows.

The engine removes duplicates. This script only compares the rows it wrote
with the rows the engine returned.
"""

import os
import shutil
import subprocess
import sys
import tempfile

SRC = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
FLAGS = ""
for arg in sys.argv[1:]:
    if arg.startswith("--flags="):
        FLAGS = arg.split("=", 1)[1]

SOURCES = [
    "external_driver.cpp",
    "defs.cpp",
    "Assert.cpp",
    "Record.cpp",
    "Iterator.cpp",
    "Scan.cpp",
    "Sort.cpp",
    "Write.cpp",
    "Witness.cpp",
    "InStream.cpp",
    "Aggregate.cpp",
    "MergeJoin.cpp", "HashJoin.cpp",
    "Filter.cpp",
    "RunStore.cpp",
]

PASSED = 0
FAILED = 0


def case(name, fn):
    global PASSED, FAILED
    try:
        fn()
    except Exception as exc:
        FAILED += 1
        print("FAIL %s: %s" % (name, exc))
    else:
        PASSED += 1
        print("PASS %s" % name)


def write_header(directory, memory, page):
    os.makedirs(directory, exist_ok=True)
    source = os.path.join(SRC, "MemHierarchy.h")
    lines = []
    with open(source, "r", encoding="ascii") as handle:
        for line in handle:
            if line.startswith("#define MEMORY_SIZE"):
                lines.append("#define MEMORY_SIZE     %dUL\n" % memory)
            elif line.startswith("#define HDD_PAGE_SIZE"):
                lines.append("#define HDD_PAGE_SIZE   %dUL\n" % page)
            else:
                lines.append(line)
    with open(os.path.join(directory, "MemHierarchy.h"), "w", encoding="ascii") as handle:
        handle.writelines(lines)


def compile_driver(directory, memory=None, page=None):
    os.makedirs(directory, exist_ok=True)
    binary = os.path.join(directory, "external_driver")
    cmd = ["g++", "-pthread"]
    if memory is not None:
        header = os.path.join(directory, "mem")
        write_header(header, memory, page)
        cmd.append("-I" + header)
    cmd.append("-I" + SRC)
    if FLAGS:
        cmd.extend(FLAGS.split())
    else:
        cmd.extend(["-std=c++11", "-Wall", "-pedantic", "-O1"])
    cmd.extend(["-o", binary])
    cmd.extend(os.path.join(SRC, name) for name in SOURCES)
    proc = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE, universal_newlines=True)
    if proc.returncode != 0:
        raise AssertionError(proc.stderr)
    return binary


def run(binary, args):
    return subprocess.run(
        [binary] + args,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        universal_newlines=True,
        timeout=120,
    )


def result_line(stdout):
    for line in stdout.splitlines():
        if line.startswith("RESULT "):
            return line
    raise AssertionError("missing RESULT\n%s" % stdout)


def fields(line):
    values = {}
    for part in line.split()[1:]:
        key, value = part.split("=", 1)
        values[key] = value
    return values


def write_tsv(path, rows, header):
    with open(path, "w", encoding="ascii", newline="\n") as handle:
        handle.write(header + "\n")
        for row in rows:
            cells = []
            for cell in row:
                cells.append("\\N" if cell is None else cell)
            handle.write("\t".join(cells) + "\n")


def read_tsv(path):
    with open(path, "r", encoding="ascii") as handle:
        text = handle.read().split("\n")
    if text and text[-1] == "":
        text.pop()
    if not text:
        return []
    rows = []
    for line in text:
        cells = []
        for cell in line.split("\t"):
            cells.append(None if cell == "\\N" else cell)
        rows.append(tuple(cells))
    return rows


def order_key(row):
    return tuple((0, "") if cell is None else (1, cell) for cell in row)


def oracle(rows):
    ordered = sorted(rows, key=order_key)
    unique = []
    previous = None
    for row in ordered:
        if previous is not None and row == previous:
            continue
        unique.append(row)
        previous = row
    return unique


def execute(binary, mode, rows, keys, header):
    work = tempfile.mkdtemp(prefix="cs764-distinct-")
    try:
        source = os.path.join(work, "in.tsv")
        output = os.path.join(work, "out.tsv")
        write_tsv(source, rows, header)
        proc = run(binary, [mode, source, output, ",".join(str(key) for key in keys)])
        if proc.returncode != 0:
            raise AssertionError(proc.stdout + proc.stderr)
        info = fields(result_line(proc.stdout))
        if int(info["peak"]) > int(info["budget"]):
            raise AssertionError("peak exceeds budget: %s" % info)
        if int(info["temps"]) != 0:
            raise AssertionError("temporary directories left: %s" % info)
        if info.get("alloc_tracked") == "1" and int(info["alloc_peak"]) > int(info["budget"]):
            raise AssertionError("alloc peak exceeds budget: %s" % info)
        got = read_tsv(output)
        expect = oracle(rows)
        if got != expect:
            raise AssertionError("mismatch\n%s\n%s" % (got, expect))
        if info["input"] != str(len(rows)) or info["output"] != str(len(expect)):
            raise AssertionError(info)
        return info
    finally:
        shutil.rmtree(work, ignore_errors=True)


def show(label, info):
    alloc = info.get("alloc_peak", "off")
    if info.get("alloc_tracked") != "1":
        alloc = "off"
    print("  %s input=%s output=%s removed=%s runs=%s rounds=%s peak=%s alloc=%s"
          % (label, info["input"], info["output"],
             int(info["input"]) - int(info["output"]),
             info["runs"], info["rounds"], info["peak"], alloc))


def main():
    work = tempfile.mkdtemp(prefix="cs764-distinct-build-")
    try:
        default = compile_driver(os.path.join(work, "default"))
        small = compile_driver(os.path.join(work, "small"), 4096, 128)
        multi = compile_driver(os.path.join(work, "multi"), 4096, 800)

        def test_shapes():
            header = "a\tb"
            shapes = {
                "empty": [],
                "single": [("only", "row")],
                "all-same": [("same", "row")] * 6,
                "all-different": [("k%d" % i, "v%d" % i) for i in range(5)],
                "adjacent": [("a", "1"), ("a", "1"), ("b", "2"), ("b", "2")],
                "scattered": [("b", "2"), ("a", "1"), ("b", "2"), ("a", "1"), ("c", "3")],
                "nulls": [(None, None), ("a", None), (None, None), (None, "a"), ("a", None)],
                "prefix": [("shared-prefix", "aaa"), ("shared-prefix", "aaa"), ("shared-prefix", "aab")],
                "text-not-number": [("01", "x"), ("1", "x"), ("01", "x"), ("1", "y")],
            }
            for name, rows in shapes.items():
                for mode in ("sort-distinct", "instream-distinct"):
                    info = execute(default, mode, rows, [0, 1], header)
                    if info.get("verified") != "1":
                        raise AssertionError(info)
                    if name == "empty" and (info["runs"] != "0" or info["output"] != "0"):
                        raise AssertionError(info)
                    print("  shape %s %s input=%s output=%s runs=%s" % (
                        name, mode, info["input"], info["output"], info["runs"]))

        def test_scales():
            header = "a\tb"

            def rows_with_cross_duplicates(count):
                rows = [("k%03d" % i, "v%03d" % i) for i in range(count)]
                rows.insert(count // 2, rows[0])
                rows.append(rows[1])
                rows.append(rows[-2])
                return rows

            memory_rows = [("same", "row-%02d" % (i % 7)) for i in range(20)]
            info = execute(default, "sort-distinct-alloc", memory_rows, [0, 1], header)
            if info["runs"] != "0" or info["rounds"] != "0":
                raise AssertionError(info)
            show("in-memory", info)
            other = execute(default, "instream-distinct", memory_rows, [0, 1], header)
            if other["output"] != info["output"] or other["runs"] != "0":
                raise AssertionError(other)

            one = rows_with_cross_duplicates(70)
            info = execute(small, "sort-distinct-alloc", one, [0, 1], header)
            if int(info["runs"]) < 2 or int(info["rounds"]) != 1:
                raise AssertionError("expected one merge round: %s" % info)
            show("one-round", info)
            streamed = execute(small, "instream-distinct", one, [0, 1], header)
            if streamed["output"] != info["output"]:
                raise AssertionError(streamed)

            many = rows_with_cross_duplicates(80)
            info = execute(multi, "sort-distinct-alloc", many, [0, 1], header)
            if int(info["rounds"]) < 2 or int(info["runs"]) <= int(info["fan_in_limit"]):
                raise AssertionError("expected multiple merge rounds: %s" % info)
            show("multi-round", info)
            streamed = execute(multi, "instream-distinct", many, [0, 1], header)
            if streamed["output"] != info["output"] or int(streamed["rounds"]) < 2:
                raise AssertionError(streamed)

        def test_long_single_rows():
            # One TSV row, two long fields. Success must keep both the ledger
            # and the operator-new peak inside 4096. A row that cannot fit
            # must fail before writing a run, not succeed over the budget.
            header = "a\tb"
            for width in (600, 800, 880, 900, 920):
                row = [("a" * width, "b" * width)]
                for label, binary in (("page128", small), ("page800", multi)):
                    work_row = tempfile.mkdtemp(prefix="cs764-distinct-long-")
                    try:
                        source = os.path.join(work_row, "in.tsv")
                        output = os.path.join(work_row, "out.tsv")
                        write_tsv(source, row, header)
                        proc = run(binary, ["sort-distinct-alloc", source, output, "0,1"])
                        text = proc.stdout + proc.stderr
                        if proc.returncode != 0:
                            if "does not fit" not in proc.stdout or "TEMPS 0" not in proc.stdout:
                                raise AssertionError(text)
                            print("  long n=%d %s rejected" % (width, label))
                            continue
                        info = fields(result_line(proc.stdout))
                        if int(info["peak"]) > 4096 or int(info["alloc_peak"]) > 4096:
                            raise AssertionError(info)
                        if info["output"] != "1" or int(info["temps"]) != 0:
                            raise AssertionError(info)
                        if read_tsv(output) != oracle(row):
                            raise AssertionError(text)
                        print("  long n=%d %s input=%s output=%s peak=%s alloc=%s"
                              % (width, label, info["input"], info["output"],
                                 info["peak"], info["alloc_peak"]))
                    finally:
                        shutil.rmtree(work_row, ignore_errors=True)

        case("distinct_shapes", test_shapes)
        case("distinct_memory_one_round_and_multi_round", test_scales)
        case("distinct_long_single_row_stays_inside_budget", test_long_single_rows)
    finally:
        shutil.rmtree(work, ignore_errors=True)

    print("summary cases=%d failed=%d" % (PASSED + FAILED, FAILED))
    return 1 if FAILED else 0


if __name__ == "__main__":
    sys.exit(main())
