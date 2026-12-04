#!/usr/bin/env python3
"""Filter operators against a row-by-row oracle.

The oracle keeps the original row objects, in input order. It does not
compare counts alone and it does not turn the output into a set.
"""

import os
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
OPS = ("eq", "ne", "lt", "le", "gt", "ge", "contains", "isnull", "notnull")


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
        header = os.path.join(directory, "override")
        write_header(header, memory, page)
        cmd.append("-I" + header)
    cmd.append("-I" + SRC)
    if FLAGS:
        cmd.extend(FLAGS.split())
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
        timeout=180,
    )


def write_tsv(path, rows, header):
    with open(path, "w", encoding="ascii", newline="\n") as handle:
        handle.write(header + "\n")
        for row in rows:
            cells = ["\\N" if cell is None else cell for cell in row]
            handle.write("\t".join(cells) + "\n")


def read_rows(path):
    rows = []
    with open(path, "r", encoding="ascii", newline="\n") as handle:
        for line in handle:
            line = line.rstrip("\n")
            if line == "":
                rows.append([""])
                continue
            cells = []
            for cell in line.split("\t"):
                cells.append(None if cell == "\\N" else cell)
            rows.append(cells)
    return rows


def keep(row, column, op, value):
    if column < 0 or column >= len(row):
        raise AssertionError("column %s" % column)
    cell = row[column]
    if op == "isnull":
        return cell is None
    if op == "notnull":
        return cell is not None
    if cell is None:
        return False
    if op == "eq":
        return cell == value
    if op == "ne":
        return cell != value
    if op == "lt":
        return cell < value
    if op == "le":
        return cell <= value
    if op == "gt":
        return cell > value
    if op == "ge":
        return cell >= value
    if op == "contains":
        return value in cell
    raise AssertionError(op)


def apply_filter(rows, column, op, value):
    return [list(row) for row in rows if keep(row, column, op, value)]


def show(rows):
    return " | ".join("\t".join("\\N" if cell is None else cell for cell in row) for row in rows)


def field(text, name):
    prefix = name + " "
    for line in text.splitlines():
        if line.startswith(prefix):
            return line[len(prefix):]
    raise AssertionError("missing %s\n%s" % (name, text))


def cleaned(text):
    return "LIVE before=0 after=0" in text and "ITERS before=0 after=0" in text


def expect_rows(binary, rows, column, op, value, limit=0, header="a\tb"):
    directory = tempfile.mkdtemp(prefix="cs764-filter-")
    path = os.path.join(directory, "in.tsv")
    out = os.path.join(directory, "out.tsv")
    write_tsv(path, rows, header)
    proc = run(binary, [
        "filter-run", path, out, str(column), op, value, str(limit),
    ])
    text = proc.stdout + proc.stderr
    if "OP %s" % op not in text or "COLUMN %s" % column not in text:
        raise AssertionError(text)
    if not cleaned(text):
        raise AssertionError(text)
    return proc.returncode, text, read_rows(out) if os.path.exists(out) else []


def test_representative(binary):
    rows = [
        ["Ann", "junior"],
        ["Anna", "senior"],
        ["bob", "junior"],
        ["Ann", "junior"],
        [None, "junior"],
        ["10", "n"],
        ["2", "n"],
        ["01", "n"],
        ["1", "n"],
    ]
    expected = {
        "eq": apply_filter(rows, 0, "eq", "Ann"),
        "ne": apply_filter(rows, 0, "ne", "Ann"),
        "lt": apply_filter(rows, 0, "lt", "2"),
        "le": apply_filter(rows, 0, "le", "2"),
        "gt": apply_filter(rows, 0, "gt", "2"),
        "ge": apply_filter(rows, 0, "ge", "2"),
        "contains": apply_filter(rows, 0, "contains", "n"),
        "isnull": apply_filter(rows, 0, "isnull", ""),
        "notnull": apply_filter(rows, 0, "notnull", ""),
    }
    values = {
        "eq": "Ann", "ne": "Ann", "lt": "2", "le": "2", "gt": "2", "ge": "2",
        "contains": "n", "isnull": "", "notnull": "",
    }
    for op in OPS:
        code, text, got = expect_rows(binary, rows, 0, op, values[op])
        if code != 0 or "VERIFIED 1" not in text or got != expected[op]:
            raise AssertionError("%s\n%s\n%s" % (op, got, text))
        print("REP %s %s" % (op, show(got)))
    print("EVIDENCE nine operators")


def test_shapes(binary):
    rows = [["a"], ["b"], ["a"], ["c"], ["b"]]
    samples = [
        ([], "eq", "a"),
        ([["only"]], "eq", "only"),
        ([["only"]], "eq", "other"),
        (rows, "eq", "a"),
        (rows, "ne", "a"),
        ([["a"], ["a"], ["a"]], "eq", "a"),
        ([["a"], ["a"], ["a"]], "eq", "z"),
        ([["m"], ["a"], ["z"]], "eq", "m"),
        ([["m"], ["a"], ["z"]], "eq", "a"),
        ([["m"], ["a"], ["z"]], "eq", "z"),
    ]
    for table, op, value in samples:
        code, text, got = expect_rows(binary, table, 0, op, value, header="a")
        if code != 0 or got != apply_filter(table, 0, op, value) or "VERIFIED 1" not in text:
            raise AssertionError("%s %s %s\n%s" % (table, op, got, text))
    print("EVIDENCE empty single all none partial position duplicates")


def test_literals(binary):
    rows = [
        ["Ann"],
        ["ann"],
        ["Ann "],
        [" Ann"],
        ["abcdefghijX"],
        ["abcdefghijY"],
        ["01"],
        ["1"],
        ["10"],
        ["2"],
        [None],
    ]
    long_value = "L" * 80
    rows.append([long_value])
    rows.append([long_value + "Z"])
    checks = [
        ("eq", "Ann"),
        ("eq", "ann"),
        ("eq", "Ann "),
        ("eq", " Ann"),
        ("lt", "abcdefghijY"),
        ("eq", "01"),
        ("eq", "1"),
        ("lt", "2"),
        ("eq", ""),
        ("ne", ""),
        ("contains", ""),
        ("eq", "\\N"),
        ("contains", long_value),
        ("eq", long_value),
    ]
    for op, value in checks:
        code, text, got = expect_rows(binary, rows, 0, op, value, header="a")
        if code != 0 or got != apply_filter(rows, 0, op, value):
            raise AssertionError("%s %r %s\n%s" % (op, value, got, text))
    directory = tempfile.mkdtemp(prefix="cs764-filter-mem-")
    out = os.path.join(directory, "out.tsv")
    mem_rows = [["",], ["Ann"], [None], ["Anna"]]
    for op, value in (("eq", ""), ("contains", ""), ("eq", "Ann"), ("isnull", "")):
        proc = run(binary, ["filter-mem", out, "0", op, value])
        text = proc.stdout + proc.stderr
        if proc.returncode != 0 or read_rows(out) != apply_filter(mem_rows, 0, op, value):
            raise AssertionError("%s %r %s\n%s" % (op, value, read_rows(out), text))
        if "POINT memory" not in text or "OP %s" % op not in text or "VERIFIED 1" not in text:
            raise AssertionError(text)
    code, text, got = expect_rows(binary, rows, 0, "isnull", "NULLPTR", header="a")
    if code != 0 or got != apply_filter(rows, 0, "isnull", ""):
        raise AssertionError(text)
    code, text, got = expect_rows(binary, rows, 0, "notnull", "NULLPTR", header="a")
    if code != 0 or got != apply_filter(rows, 0, "notnull", ""):
        raise AssertionError(text)
    code, text, _got = expect_rows(binary, rows, 0, "eq", "NULLPTR", header="a")
    if code == 0 or "filter value is missing" not in text or "POINT constructor" not in text:
        raise AssertionError(text)
    if not cleaned(text) or "OP eq" not in text or "VERIFIED 0" not in text:
        raise AssertionError(text)
    print("EVIDENCE case space prefix digits null empty nullptr")


def test_contains_marks(binary):
    rows = [
        ["xyz"],
        ["hello"],
        ["say hello now"],
        ["hello world"],
        ["100%"],
        ["100"],
        ["a_b"],
        ["ab"],
        ["a\\b"],
        ["%"],
        ["_"],
        ["\\"],
        [None],
    ]
    for value in ("xy", "y", "yz", "q", "", "%", "_", "\\", "hello"):
        code, text, got = expect_rows(binary, rows, 0, "contains", value, header="a")
        if code != 0 or got != apply_filter(rows, 0, "contains", value):
            raise AssertionError("%r %s\n%s" % (value, got, text))
    print("EVIDENCE contains anchors marks empty")


def test_rejected(binary):
    directory = tempfile.mkdtemp(prefix="cs764-filter-bad-")
    path = os.path.join(directory, "in.tsv")
    out = os.path.join(directory, "out.tsv")
    write_tsv(path, [], "a\tb")
    proc = run(binary, ["filter-run", path, out, "5", "eq", "Ann", "0"])
    text = proc.stdout + proc.stderr
    if proc.returncode == 0 or "invalid filter column" not in text or "OP eq" not in text:
        raise AssertionError(text)
    if "POINT constructor" not in text or not cleaned(text):
        raise AssertionError(text)
    write_tsv(path, [["a", "b"]], "a\tb")
    proc = run(binary, ["filter-run", path, out, "-1", "eq", "a", "0"])
    text = proc.stdout + proc.stderr
    if proc.returncode == 0 or "invalid filter column" not in text or "OP eq" not in text:
        raise AssertionError(text)
    proc = run(binary, ["filter-run", path, out, "0", "bad", "a", "0"])
    text = proc.stdout + proc.stderr
    if proc.returncode == 0 or "invalid filter operator" not in text or "OP bad" not in text:
        raise AssertionError(text)
    proc = run(binary, ["filter-unknown", path, out, "5", "eq", "a"])
    text = proc.stdout + proc.stderr
    if proc.returncode == 0 or "invalid filter column" not in text or "POINT unknown-schema" not in text:
        raise AssertionError(text)
    if not cleaned(text) or "VERIFIED 0" not in text or "OP eq" not in text:
        raise AssertionError(text)
    proc = run(binary, ["filter-unknown", path, out, "0", "eq", "a"])
    text = proc.stdout + proc.stderr
    if proc.returncode != 0 or read_rows(out) != [["a", "b"]] or "VERIFIED 1" not in text:
        raise AssertionError(text)
    write_tsv(path, [], "a\tb")
    proc = run(binary, ["filter-unknown", path, out, "5", "eq", "a"])
    text = proc.stdout + proc.stderr
    if proc.returncode != 0 or "VERIFIED 1" not in text or read_rows(out) != []:
        raise AssertionError(text)
    print("EVIDENCE invalid column op unknown schema")


def test_exercise(binary):
    rows = [["Ann", "1"], ["Bob", "2"], ["Ann", "1"], ["Cat", "3"]]
    directory = tempfile.mkdtemp(prefix="cs764-filter-ex-")
    path = os.path.join(directory, "in.tsv")
    out = os.path.join(directory, "out.tsv")
    write_tsv(path, rows, "a\tb")
    expected = apply_filter(rows, 0, "eq", "Ann")
    for mode in ("eof", "rerun", "interleave"):
        proc = run(binary, ["filter-exercise", path, out, "0", "eq", "Ann", mode])
        text = proc.stdout + proc.stderr
        if proc.returncode != 0 or read_rows(out) != expected or "VERIFIED 1" not in text:
            raise AssertionError(text)
        if "OP eq" not in text or "POINT %s" % mode not in text or "MATCH 1" not in text:
            raise AssertionError(text)
        if not cleaned(text):
            raise AssertionError(text)
    code, text, got = expect_rows(binary, rows, 0, "eq", "Ann", limit=1)
    if code != 0 or got != [expected[0]] or "VERIFIED 0" not in text or "READS 1" not in text:
        raise AssertionError(text)
    print("EVIDENCE eof rerun interleave early stop")


def sort_key(row, column):
    cell = row[column]
    return (cell is not None, "" if cell is None else cell)


def test_pipelines(binary):
    directory = tempfile.mkdtemp(prefix="cs764-filter-pipe-")
    path = os.path.join(directory, "in.tsv")
    out = os.path.join(directory, "out.tsv")
    rows = [["c", "1"], ["a", "2"], ["b", "1"], ["a", "9"], [None, "3"]]
    write_tsv(path, rows, "k\tv")
    filtered = apply_filter(rows, 1, "eq", "1")
    proc = run(binary, ["filter-sort", path, out, "1", "eq", "1", "0"])
    text = proc.stdout + proc.stderr
    wanted = sorted(filtered, key=lambda row: sort_key(row, 0))
    if proc.returncode != 0 or read_rows(out) != wanted or "VERIFIED 1" not in text:
        raise AssertionError("%s\n%s" % (read_rows(out), text))
    if "OP eq" not in text or "POINT sort" not in text:
        raise AssertionError(text)
    proc = run(binary, ["filter-double", path, out, "1", "eq", "1", "0", "lt", "c"])
    text = proc.stdout + proc.stderr
    double = apply_filter(filtered, 0, "lt", "c")
    if proc.returncode != 0 or read_rows(out) != double or "OP eq+lt" not in text:
        raise AssertionError("%s\n%s" % (read_rows(out), text))
    if "POINT double" not in text or "VERIFIED 1" not in text:
        raise AssertionError(text)
    counted_rows = [["a", "1"], ["b", "1"], ["a", "2"], ["a", "1"]]
    write_tsv(path, counted_rows, "k\tv")
    proc = run(binary, ["filter-count", path, out, "1", "eq", "1", "0"])
    text = proc.stdout + proc.stderr
    if proc.returncode != 0 or read_rows(out) != [["a", "2"], ["b", "1"]] or "POINT count" not in text:
        raise AssertionError("%s\n%s" % (read_rows(out), text))
    left_path = os.path.join(directory, "left.tsv")
    right_path = os.path.join(directory, "right.tsv")
    write_tsv(left_path, [["1", "keep"], ["2", "drop"], ["3", "keep"]], "id\tname")
    write_tsv(right_path, [["1", "L"], ["3", "R"]], "id\ttag")
    proc = run(binary, ["filter-join", left_path, right_path, out, "1", "eq", "keep"])
    text = proc.stdout + proc.stderr
    joined = [["1", "keep", "1", "L"], ["3", "keep", "3", "R"]]
    if proc.returncode != 0 or read_rows(out) != joined or "POINT join" not in text:
        raise AssertionError("%s\n%s" % (read_rows(out), text))
    if "OP eq" not in text or "VERIFIED 1" not in text:
        raise AssertionError(text)
    write_tsv(left_path, [["1", "a"]], "id\tname")
    write_tsv(right_path, [["1", "a"], ["2", "b"]], "id\tname")
    proc = run(binary, ["filter-outer", left_path, right_path, out, "0", "isnull", ""])
    text = proc.stdout + proc.stderr
    if proc.returncode != 0 or read_rows(out) != [[None, None, "2", "b"]]:
        raise AssertionError("%s\n%s" % (read_rows(out), text))
    if "OP isnull" not in text or "POINT outer" not in text or "VERIFIED 1" not in text:
        raise AssertionError(text)
    write_tsv(path, [["a", "b"], ["c", "d"]], "a\tb")
    proc = run(binary, ["filter-sort", path, out, "0", "eq", "missing", "0"])
    text = proc.stdout + proc.stderr
    if proc.returncode != 0 or read_rows(out) != [] or "VERIFIED 1" not in text:
        raise AssertionError(text)
    proc = run(binary, ["filter-empty-key", path, "0", "eq", "missing", "5"])
    text = proc.stdout + proc.stderr
    if proc.returncode == 0 or "invalid sort key" not in text or "VERIFIED 0" not in text:
        raise AssertionError(text)
    if "OP eq" not in text or "POINT empty-key" not in text or not cleaned(text):
        raise AssertionError(text)
    print("EVIDENCE sort double count join outer empty schema")


def test_faults(binary):
    directory = tempfile.mkdtemp(prefix="cs764-filter-fault-")
    path = os.path.join(directory, "in.tsv")
    out = os.path.join(directory, "out.tsv")
    faults = [
        ("prefix", [["Ann", "1"], ["Anna", "2"], ["Bob", "3"]], 0, "eq", "Ann"),
        ("reverse", [["a"], ["b"], ["c"]], 0, "lt", "b"),
        ("nenull", [[None], ["a"], ["b"]], 0, "ne", "a"),
        ("containseq", [["hello"], ["hello world"], ["he"]], 0, "contains", "hello"),
        ("emptymiss", [["a"], ["b"], [None]], 0, "contains", ""),
        ("swapnull", [[None], ["a"]], 0, "isnull", ""),
        ("drop", [["Ann"], ["Ann"], ["Bob"]], 0, "eq", "Ann"),
        ("dup", [["Ann", "1"], ["Bob", "2"]], 0, "eq", "Ann"),
        ("mutate", [["1001", "Ann", "junior"], ["1002", "Bob", "senior"]], 1, "eq", "Ann"),
        ("swap", [["Ann", "1"], ["Amy", "2"], ["Bob", "3"]], 0, "contains", "A"),
        ("preskip", [["Ann", "1"], ["Bob", "2"], ["Ann", "3"]], 0, "eq", "Ann"),
        ("droplast", [["Ann", "1"], ["Amy", "2"]], 0, "contains", "A"),
        ("keepfail", [["Bob", "1"], ["Ann", "2"]], 0, "eq", "Ann"),
    ]
    for name, rows, column, op, value in faults:
        header = "a\tb\tc" if rows and len(rows[0]) == 3 else ("a\tb" if rows and len(rows[0]) == 2 else "a")
        write_tsv(path, rows, header)
        proc = run(binary, ["filter-fault", path, out, str(column), op, value, name])
        text = proc.stdout + proc.stderr
        got = read_rows(out)
        oracle = apply_filter(rows, column, op, value)
        if got == oracle:
            raise AssertionError("%s did not change the result %s" % (name, got))
        if proc.returncode == 0 or "VERIFIED 1" in text or "RESULT ok" in text:
            raise AssertionError(text)
        if "OP %s" % op not in text or "POINT %s" % name not in text:
            raise AssertionError(text)
        if "witness:" not in text and "filter input summary changed" not in text:
            raise AssertionError(text)
        if not cleaned(text):
            raise AssertionError(text)
    print("EVIDENCE witness faults")


def test_children(binary):
    directory = tempfile.mkdtemp(prefix="cs764-filter-child-")
    path = os.path.join(directory, "in.tsv")
    out = os.path.join(directory, "out.tsv")
    write_tsv(path, [["Ann"], ["Bob"], ["Cat"]], "a")
    proc = run(binary, ["filter-child", path, out, "0", "eq", "Ann", "init", "0"])
    text = proc.stdout + proc.stderr
    if proc.returncode == 0 or "child init failed" not in text or "POINT child-init" not in text:
        raise AssertionError(text)
    if "OP eq" not in text or "VERIFIED 0" not in text or not cleaned(text) or read_rows(out):
        raise AssertionError(text)
    proc = run(binary, ["filter-child", path, out, "0", "eq", "Ann", "next", "0"])
    text = proc.stdout + proc.stderr
    if proc.returncode == 0 or "child next failed" not in text or "POINT child-next" not in text:
        raise AssertionError(text)
    if read_rows(out) or "VERIFIED 0" not in text or not cleaned(text):
        raise AssertionError(text)
    proc = run(binary, ["filter-child", path, out, "0", "eq", "Ann", "after", "1"])
    text = proc.stdout + proc.stderr
    if proc.returncode == 0 or "child next failed" not in text or "POINT child-next-after" not in text:
        raise AssertionError(text)
    if read_rows(out) != [["Ann"]] or "VERIFIED 0" not in text or not cleaned(text):
        raise AssertionError("%s\n%s" % (read_rows(out), text))
    write_tsv(path, [["a"], ["b"], ["c"]], "a")
    proc = run(binary, ["filter-child", path, out, "0", "eq", "z", "eof", "3"])
    text = proc.stdout + proc.stderr
    if proc.returncode == 0 or "child next failed" not in text or "POINT child-eof" not in text:
        raise AssertionError(text)
    if read_rows(out) or "RESULT ok" in text or "VERIFIED 1" in text or not cleaned(text):
        raise AssertionError(text)
    print("EVIDENCE child init next after eof")


def test_reads_and_memory(binary):
    directory = tempfile.mkdtemp(prefix="cs764-filter-mem-")
    path = os.path.join(directory, "in.tsv")
    out = os.path.join(directory, "out.tsv")
    rows = [["no"]] * 99 + [["yes"]] + [["no"]] * 50
    write_tsv(path, rows, "a")
    proc = run(binary, ["filter-run", path, out, "0", "eq", "yes", "1"])
    text = proc.stdout + proc.stderr
    if proc.returncode != 0 or read_rows(out) != [["yes"]] or "READS 100" not in text:
        raise AssertionError(text)
    if "VERIFIED 0" not in text:
        raise AssertionError(text)
    small = [["n"]] * 20
    write_tsv(path, small, "a")
    proc = run(binary, ["filter-run", path, out, "0", "eq", "y", "0"])
    text = proc.stdout + proc.stderr
    if proc.returncode != 0:
        raise AssertionError(text)
    small_peak = int(field(text, "PEAK"))
    big = [["n", "x"]] * 100000
    big[-1] = ["y", "x"]
    write_tsv(path, big, "a\tb")
    proc = run(binary, ["filter-run", path, out, "0", "eq", "y", "0"])
    text = proc.stdout + proc.stderr
    if proc.returncode != 0 or read_rows(out) != [["y", "x"]] or "VERIFIED 1" not in text:
        raise AssertionError(text)
    big_peak = int(field(text, "PEAK"))
    if small_peak > 4 or big_peak > small_peak + 1:
        raise AssertionError("peaks small=%s big=%s\n%s" % (small_peak, big_peak, text))
    print("EVIDENCE reads=100 peak small=%s big=%s" % (small_peak, big_peak))


def test_fixed(binary):
    directory = tempfile.mkdtemp(prefix="cs764-filter-fixed-")
    out = os.path.join(directory, "out.tsv")
    proc = run(binary, ["filter-fixed", out, "3", "8", "notnull", "0", ""])
    text = proc.stdout + proc.stderr
    if proc.returncode != 0 or "ROWS 3" not in text or "OP notnull" not in text or "POINT fixed" not in text:
        raise AssertionError(text)
    proc = run(binary, ["filter-fixed", out, "3", "8", "isnull", "0", ""])
    text = proc.stdout + proc.stderr
    if proc.returncode != 0 or "ROWS 0" not in text or "VERIFIED 1" not in text:
        raise AssertionError(text)
    proc = run(binary, ["filter-fixed", out, "3", "8", "eq", "1", "x"])
    text = proc.stdout + proc.stderr
    if proc.returncode == 0 or "invalid filter column" not in text or "OP eq" not in text:
        raise AssertionError(text)
    print("EVIDENCE fixed-length column 0")


def test_alloc(binary):
    directory = tempfile.mkdtemp(prefix="cs764-filter-alloc-")
    path = os.path.join(directory, "in.tsv")
    write_tsv(path, [["abcdef"], ["xyzxyz"]], "a")
    value = "Q" * 64
    proc = run(binary, ["filter-alloc", path, "0", "contains", value])
    text = proc.stdout + proc.stderr
    if "OP contains" not in text or "POINT alloc-scan" not in text:
        raise AssertionError(text)
    if "tracked=0" in text:
        if "sanitize" not in FLAGS and "fsanitize" not in FLAGS:
            raise AssertionError(text)
        if "NOTE operator-new failure scan was not run" not in text or "cleaned=1" not in text:
            raise AssertionError(text)
        print("NOTE operator-new failure scan was not run under ASan; not counted as passed")
        return
    if "tracked=1" not in text or "cleaned=1" not in text or "failures=0" in text:
        raise AssertionError(text)
    if "plan literal and iterator" not in text:
        raise AssertionError(text)
    alloc_lines = [line for line in text.splitlines() if line.startswith("ALLOCS ")]
    if not alloc_lines:
        raise AssertionError(text)
    before, after = None, None
    for part in alloc_lines[-1].split()[1:]:
        key, value = part.split("=", 1)
        if key == "before":
            before = value
        elif key == "after":
            after = value
    if before is None or before != after:
        raise AssertionError(text)
    print("EVIDENCE alloc scan allocs=%s" % before)


def block(text, point, stage):
    lines = text.splitlines()
    for index, line in enumerate(lines):
        if line == "POINT %s" % point and index + 1 < len(lines) and lines[index + 1] == "STAGE %s" % stage:
            chunk = lines[index:index + 6]
            return "\n".join(chunk)
    raise AssertionError("missing %s %s\n%s" % (point, stage, text))


def test_cleanup(binary):
    proc = run(binary, ["filter-cleanup"])
    text = proc.stdout + proc.stderr
    if proc.returncode != 0 or "RESULT ok" not in text:
        raise AssertionError(text)
    invalid = block(text, "invalid-column", "released")
    missing = block(text, "missing-value", "released")
    if "CHILD born=1 dead=1 live=0" not in invalid or "invalid filter column" not in text:
        raise AssertionError(text)
    if "CHILD born=1 dead=1 live=0" not in missing or "filter value is missing" not in text:
        raise AssertionError(text)
    if "ITER born=0 dead=0 live=0" not in invalid or "FILTER_ITERS 0" not in invalid:
        raise AssertionError(text)
    if "NOTE operator-new failure injection was not run" in text:
        if "sanitize" not in FLAGS and "fsanitize" not in FLAGS:
            raise AssertionError(text)
        print("NOTE operator-new failure injection was not run; not counted as passed")
        print("EVIDENCE invalid parameter cleanup")
        return
    for point in ("object-alloc", "literal-alloc"):
        released = block(text, point, "released")
        if "CHILD born=1 dead=1 live=0" not in released or "ITER born=0 dead=0 live=0" not in released:
            raise AssertionError(released)
        if "FILTER_ITERS 0" not in released:
            raise AssertionError(released)
    held = block(text, "iterator-alloc", "held")
    released = block(text, "iterator-alloc", "released")
    if "CHILD born=1 dead=0 live=1" not in held or "ITER born=1 dead=1 live=0" not in held:
        raise AssertionError(held)
    if "CHILD born=1 dead=1 live=0" not in released or "ITER born=1 dead=1 live=0" not in released:
        raise AssertionError(released)
    if text.count("ERROR bad_alloc") < 3:
        raise AssertionError(text)
    print("EVIDENCE object literal iterator and parameter cleanup")


def test_spill(binary):
    directory = tempfile.mkdtemp(prefix="cs764-filter-spill-")
    path = os.path.join(directory, "in.tsv")
    out = os.path.join(directory, "out.tsv")
    rows = [["%03d" % number, "v"] for number in range(59, -1, -1)]
    write_tsv(path, rows, "k\tv")
    proc = run(binary, ["filter-spill", path, out, "0", "lt", "030"])
    text = proc.stdout + proc.stderr
    wanted = [["%03d" % number, "v"] for number in range(0, 30)]
    if proc.returncode != 0 or read_rows(out) != wanted or "VERIFIED 1" not in text:
        raise AssertionError("%s\n%s" % (read_rows(out)[:5], text))
    runs = int(field(text, "RUNS"))
    if runs < 2 or "OP lt" not in text or "POINT spill" not in text:
        raise AssertionError(text)
    print("EVIDENCE upstream spill runs=%s" % runs)


def main():
    build = tempfile.mkdtemp(prefix="cs764-filter-build-")
    binary = compile_driver(build)
    case("representative", lambda: test_representative(binary))
    case("shapes", lambda: test_shapes(binary))
    case("literals", lambda: test_literals(binary))
    case("contains", lambda: test_contains_marks(binary))
    case("rejected", lambda: test_rejected(binary))
    case("exercise", lambda: test_exercise(binary))
    case("pipelines", lambda: test_pipelines(binary))
    case("faults", lambda: test_faults(binary))
    case("children", lambda: test_children(binary))
    case("reads-memory", lambda: test_reads_and_memory(binary))
    case("fixed", lambda: test_fixed(binary))
    case("alloc", lambda: test_alloc(binary))
    case("cleanup", lambda: test_cleanup(binary))
    spill_dir = tempfile.mkdtemp(prefix="cs764-filter-spill-build-")
    spill_binary = compile_driver(spill_dir, 4096, 128)
    case("spill", lambda: test_spill(spill_binary))
    print("%d passed, %d failed" % (PASSED, FAILED))
    return 1 if FAILED else 0


if __name__ == "__main__":
    sys.exit(main())
