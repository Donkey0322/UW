#!/usr/bin/env python3
"""UNION, INTERSECT, and DIFFERENCE against a set oracle.

The oracle puts full rows in a Python set, then sorts NULL first.
It does not copy the C++ merge.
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
OPS = ("union", "intersect", "difference")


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
        timeout=120,
    )


def fields(line):
    values = {}
    for part in line.split()[1:]:
        key, value = part.split("=", 1)
        values[key] = value
    return values


def result_line(stdout):
    for line in stdout.splitlines():
        if line.startswith("RESULT "):
            return line
    raise AssertionError("missing RESULT\n%s" % stdout)


def write_tsv(path, rows, header):
    with open(path, "w", encoding="ascii", newline="\n") as handle:
        handle.write(header + "\n")
        for row in rows:
            cells = ["\\N" if cell is None else cell for cell in row]
            handle.write("\t".join(cells) + "\n")


def read_rows(path):
    if not os.path.exists(path):
        return []
    rows = []
    with open(path, "r", encoding="ascii") as handle:
        for line in handle:
            line = line.rstrip("\n")
            if line == "":
                continue
            rows.append([None if cell == "\\N" else cell for cell in line.split("\t")])
    return rows


def order_key(row):
    return tuple((0, "") if cell is None else (1, cell) for cell in row)


def oracle(left, right, op):
    left_set = set(tuple(row) for row in left)
    right_set = set(tuple(row) for row in right)
    if op == "union":
        chosen = left_set | right_set
    elif op == "intersect":
        chosen = left_set & right_set
    else:
        chosen = left_set - right_set
    return [list(row) for row in sorted(chosen, key=order_key)]


def run_op(binary, left, right, op, header_l="a\tb", header_r=None, mode="scan",
           limit="all", opaque="none", alloc=False):
    if header_r is None:
        header_r = header_l
    directory = tempfile.mkdtemp(prefix="cs764-set-")
    left_path = os.path.join(directory, "left.tsv")
    right_path = os.path.join(directory, "right.tsv")
    out_path = os.path.join(directory, "out.tsv")
    write_tsv(left_path, left, header_l)
    write_tsv(right_path, right, header_r)
    command = "set-tsv-alloc" if alloc else "set-tsv"
    proc = run(binary, [
        command, left_path, right_path, out_path, op, mode, limit, opaque,
    ])
    text = proc.stdout + proc.stderr
    if proc.returncode != 0:
        raise AssertionError(text)
    info = fields(result_line(proc.stdout))
    got = read_rows(out_path)
    if info["temps"] != "0" or info["live"] != "0":
        raise AssertionError(info)
    if int(info["peak"]) > int(info["budget"]):
        raise AssertionError(info)
    if info["alloc_tracked"] == "1":
        if int(info["alloc_peak"]) > int(info["budget"]):
            raise AssertionError(info)
        if int(info["alloc_peak"]) < int(info["peak"]):
            raise AssertionError(info)
    if limit == "all" and info["verified"] != "1":
        raise AssertionError(info)
    if limit != "all" and info["verified"] != "0":
        raise AssertionError(info)
    if opaque == "none" and limit == "all" and got != oracle(left, right, op):
        raise AssertionError("%s\n got %s\n want %s" % (op, got, oracle(left, right, op)))
    return info, got


def test_shapes(binary):
    left = [["k", "a"], ["k", "a"], ["m", "b"], ["z", "c"]]
    right = [["k", "a"], ["m", "q"], ["m", "q"]]
    expect = {
        "union": [["k", "a"], ["m", "b"], ["m", "q"], ["z", "c"]],
        "intersect": [["k", "a"]],
        "difference": [["m", "b"], ["z", "c"]],
    }
    for op in OPS:
        info, got = run_op(binary, left, right, op)
        if got != expect[op]:
            raise AssertionError("%s %s" % (op, got))
        print("EVIDENCE %s rows=%s" % (op, got))
    many = [["k", "a"] for _ in range(5)]
    one = [["k", "a"]]
    for op in OPS:
        got = run_op(binary, many, one, op)[1]
        if got != oracle(many, one, op):
            raise AssertionError(got)
        if op != "difference" and got != [["k", "a"]]:
            raise AssertionError(got)
        if op == "difference" and got != []:
            raise AssertionError(got)
    only_left = [["k", "a"] for _ in range(4)]
    for op in ("union", "difference"):
        if run_op(binary, only_left, [], op)[1] != [["k", "a"]]:
            raise AssertionError(op)
    if run_op(binary, only_left, [], "intersect")[1] != []:
        raise AssertionError("intersect empty")
    for op in OPS:
        run_op(binary, [], [], op)
        run_op(binary, [], [["a", "R"]], op)
        run_op(binary, [["a", "L"]], [], op)
        run_op(binary, [["a", "L"]], [["a", "L"]], op)
        run_op(binary, [["a", "L"]], [["b", "R"]], op)
        run_op(binary, [["a", "1"], ["b", "2"]], [["c", "3"], ["d", "4"]], op)
        run_op(binary, [["a", "1"], ["b", "2"]], [["b", "2"], ["c", "3"]], op)
    nulls_l = [[None, None], [None, "a"], ["k", None], ["k", "a"]]
    nulls_r = [[None, None], [None, "b"], ["k", None]]
    for op in OPS:
        got = run_op(binary, nulls_l, nulls_r, op)[1]
        if op == "intersect" and [None, None] not in got:
            raise AssertionError(got)
        if op == "difference" and [None, None] in got:
            raise AssertionError(got)
        if op == "union" and [None, "a"] not in got:
            raise AssertionError(got)
    print("EVIDENCE null-set union keeps one NULL row and intersect matches NULL")
    run_op(binary, [["a", "1"], ["a", "2"]], [["a", "2"], ["a", "3"]], "union")
    prefix = "p" * 200
    run_op(
        binary,
        [[prefix, "a", "1"], [prefix, "a", "2"]],
        [[prefix, "a", "2"], [prefix, "b", "1"]],
        "union", "a\tb\tc", "a\tb\tc")
    run_op(binary, [["01", "x"]], [["1", "x"]], "intersect")
    if run_op(binary, [["01", "x"]], [["1", "x"]], "union")[1] != [["01", "x"], ["1", "x"]]:
        raise AssertionError("01 versus 1")
    run_op(binary, [["only"]], [["only"], ["other"]], "difference", "a", "a")


def test_reject(binary):
    directory = tempfile.mkdtemp(prefix="cs764-set-bad-")
    wide = os.path.join(directory, "wide.tsv")
    narrow = os.path.join(directory, "narrow.tsv")
    out = os.path.join(directory, "out.tsv")
    write_tsv(wide, [], "a\tb\tc")
    write_tsv(narrow, [], "a\tb")
    proc = run(binary, ["set-tsv", narrow, wide, out, "union"])
    text = proc.stdout + proc.stderr
    if proc.returncode == 0 or "set schema widths differ" not in text:
        raise AssertionError(text)
    if "TEMPS 0" not in text or "LIVE before=0 after=0" not in text:
        raise AssertionError(text)
    bad = os.path.join(directory, "bad.tsv")
    good = os.path.join(directory, "good.tsv")
    write_tsv(bad, [["a", "2"], ["a", "1"]], "a\tb")
    write_tsv(good, [["a", "1"]], "a\tb")
    proc = run(binary, ["set-tsv", bad, good, out, "union", "scan", "all", "none"])
    text = proc.stdout + proc.stderr
    if proc.returncode == 0 or "set input is not sorted" not in text:
        raise AssertionError(text)
    if "TEMPS 0" not in text or "LIVE before=0 after=0" not in text:
        raise AssertionError(text)
    write_tsv(bad, [["b", "1"], ["a", "9"]], "a\tb")
    proc = run(binary, ["set-tsv", good, bad, out, "intersect", "scan", "all", "none"])
    text = proc.stdout + proc.stderr
    if proc.returncode == 0 or "set input is not sorted" not in text:
        raise AssertionError(text)
    write_tsv(narrow, [["a", "1", "x"]], "a\tb\tc")
    write_tsv(good, [["a", "1"]], "a\tb")
    proc = run(binary, [
        "set-tsv", narrow, good, out, "union", "scan", "all", "hidden-both",
    ])
    text = proc.stdout + proc.stderr
    if proc.returncode == 0 or "set schema widths differ" not in text:
        raise AssertionError(text)
    if "LIVE before=0 after=0" not in text or "TEMPS 0" not in text:
        raise AssertionError(text)
    proc = run(binary, [
        "set-tsv", narrow, good, out, "difference", "scan", "all", "hidden-left",
    ])
    text = proc.stdout + proc.stderr
    if proc.returncode == 0 or "set schema widths differ" not in text:
        raise AssertionError(text)


def test_tail(binary):
    left = [["a", "L"]]
    right = [["a", "L"]] + [["m%02d" % i, "t"] for i in range(30)]
    for op in OPS:
        info, got = run_op(binary, left, right, op, alloc=True)
        if got != oracle(left, right, op):
            raise AssertionError(got)
        if int(info["right_in"]) < 31:
            raise AssertionError(info)
        if info["spills"] != "0":
            raise AssertionError(info)
    bad_tail = [["a", "L"], ["c", "2"], ["b", "1"]]
    directory = tempfile.mkdtemp(prefix="cs764-set-tail-")
    left_path = os.path.join(directory, "left.tsv")
    right_path = os.path.join(directory, "right.tsv")
    out = os.path.join(directory, "out.tsv")
    write_tsv(left_path, [["a", "L"]], "a\tb")
    write_tsv(right_path, bad_tail, "a\tb")
    proc = run(binary, [
        "set-tsv", left_path, right_path, out, "intersect", "scan", "all", "none",
    ])
    text = proc.stdout + proc.stderr
    if proc.returncode == 0 or "set input is not sorted" not in text:
        raise AssertionError(text)
    if "TEMPS 0" not in text:
        raise AssertionError(text)


def test_big(binary):
    small_info = run_op(
        binary, [["k", "a"]], [["k", "a"], ["k", "a"]], "union", alloc=True)[0]
    left = [["k", "a"] for _ in range(3)]
    right = [["k", "a"] for _ in range(2000)]
    for op, want in (("union", 1), ("intersect", 1), ("difference", 0)):
        info, got = run_op(binary, left, right, op, alloc=True)
        if len(got) != want or info["spills"] != "0":
            raise AssertionError(info)
        if int(info["left_in"]) != 3 or int(info["right_in"]) != 2000:
            raise AssertionError(info)
        if int(info["held_peak"]) > 16:
            raise AssertionError(info)
        if int(info["peak"]) > int(small_info["peak"]) + 1024:
            raise AssertionError(info)
        if info["alloc_tracked"] == "1":
            if int(info["alloc_peak"]) > int(small_info["alloc_peak"]) + 1024:
                raise AssertionError(info)
        if op == "difference":
            # The matching group produces nothing, so a limit cannot stop it.
            # A later left-only row proves the first output does not read the group.
            tail = [["a", "1"] for _ in range(2000)] + [["z", "9"]]
            early = run_op(binary, tail, [], op, limit="1", alloc=True)[0]
            if early["rows"] != "1" or early["verified"] != "0" or int(early["left_in"]) != 1:
                raise AssertionError(early)
        else:
            early, early_rows = run_op(
                binary, left, right, op, limit="1", alloc=True)
            if early["rows"] != "1" or int(early["right_in"]) != 1 or early["verified"] != "0":
                raise AssertionError(early)
            if early_rows != [["k", "a"]]:
                raise AssertionError(early_rows)
        print("EVIDENCE big %s out=%d held=%s peak=%s alloc=%s spills=%s early_in=%s" % (
            op, len(got), info["held_peak"], info["peak"], info["alloc_peak"],
            info["spills"], early["left_in"] if op == "difference" else early["right_in"]))


def test_faults(binary):
    faults = (
        ("union2", "union", [["k", "L"]], [["k", "L"]], "common row twice"),
        ("dropright", "union", [["a", "L"]], [["b", "R"]], "missing right"),
        ("multi", "intersect", [["k", "a"], ["k", "a"], ["k", "a"]],
            [["k", "a"], ["k", "a"]], "min count"),
        ("subtract", "difference", [["k", "a"], ["k", "a"], ["k", "a"]],
            [["k", "a"]], "multiset subtract"),
        ("swapdiff", "difference", [["a", "L"]], [["b", "R"]], "right minus left"),
        ("keepdup", "difference", [["a", "L"], ["a", "L"]], [["b", "R"]], "left duplicates"),
        ("first", "intersect", [["a", "1"]], [["a", "2"]], "first column"),
        ("first", "union", [["a", "1"]], [["a", "2"]], "first column union"),
        ("cross", "union", [["a", "1"], ["a", "1"], ["c", "3"]],
            [["b", "2"], ["c", "3"]], "skip both on less"),
        ("cross", "intersect", [["a", "1"], ["b", "2"], ["c", "3"]],
            [["b", "2"], ["c", "3"]], "skip both on less"),
        ("cross", "difference", [["a", "1"], ["a", "1"], ["b", "2"], ["c", "3"]],
            [["b", "2"], ["c", "3"]], "skip both on less"),
        ("preseal", "union", [["a", "1"], ["c", "3"]], [["b", "2"]],
            "skipped group before seal"),
        ("null", "union", [[None, "a"]], [[None, "a"]], "null unequal"),
        ("drop", "union", [["a", "L"], ["b", "R"]], [["c", "Z"]], "dropped row"),
        ("dup", "union", [["a", "L"]], [], "duplicated payload"),
        ("mutate", "union", [["a", "L"]], [], "mutated payload"),
        ("preskip", "union", [["a", "L"], ["b", "R"]], [], "skipped group"),
        ("droptail", "difference", [["a", "L"], ["z", "tail"]], [["a", "R"]], "missing tail"),
        ("disorder", "union", [["a", "L"]], [["c", "R"]], "wrong order"),
    )
    for name, op, left, right, label in faults:
        directory = tempfile.mkdtemp(prefix="cs764-set-fault-")
        left_path = os.path.join(directory, "left.tsv")
        right_path = os.path.join(directory, "right.tsv")
        out_path = os.path.join(directory, "out.tsv")
        write_tsv(left_path, left, "a\tb")
        write_tsv(right_path, right, "a\tb")
        proc = run(binary, ["set-fault", left_path, right_path, out_path, name, op])
        text = proc.stdout + proc.stderr
        if proc.returncode == 0 or "witness:" not in text:
            raise AssertionError("%s did not fail\n%s" % (name, text))
        if "verified=1" in text:
            raise AssertionError(name)
        if "TEMPS 0" not in text:
            raise AssertionError(text)
        got = read_rows(out_path)
        wanted = oracle(left, right, op)
        # A duplicate is rejected before Write stores the second copy, so the
        # file can still equal the oracle. The witness text is the change.
        changed = got != wanted or "duplicate row" in text or "rows out of order" in text
        if not changed:
            raise AssertionError("%s did not change the result %s" % (name, got))
        if got == wanted and "duplicate row" not in text:
            raise AssertionError("%s %s" % (name, text))
        print("EVIDENCE fault %s op=%s %s got=%s" % (name, op, label, got))


def blind_left(binary, left, right, op, header="a\tb"):
    directory = tempfile.mkdtemp(prefix="cs764-set-blind-")
    left_path = os.path.join(directory, "left.tsv")
    right_path = os.path.join(directory, "right.tsv")
    out_path = os.path.join(directory, "out.tsv")
    write_tsv(left_path, left, header)
    write_tsv(right_path, right, header)
    proc = run(binary, ["set-fault", left_path, right_path, out_path, "blindleft", op])
    text = proc.stdout + proc.stderr
    got = read_rows(out_path)
    wanted = oracle(left, right, op)
    if proc.returncode == 0 or "verified=1" in text:
        raise AssertionError(text)
    if "witness:" not in text and "set comparison is unknown" not in text:
        raise AssertionError(text)
    if "LIVE before=0 after=0" not in text or "TEMPS 0" not in text:
        raise AssertionError(text)
    if got == wanted:
        raise AssertionError("%s fault matched the oracle %s" % (op, got))
    return text, got


def test_eof_order(binary):
    # Confirmed match, confirmed mismatch, and either side reaching EOF first.
    run_op(binary, [["z", "9"]], [["a", "1"], ["b", "2"]], "difference")
    run_op(binary, [["z", "9"]], [["a", "1"], ["b", "2"], ["c", "3"]], "union")
    run_op(binary, [["a", "1"], ["z", "9"]], [["a", "1"], ["a", "1"]], "difference")
    run_op(binary, [["a", "1"], ["z", "9"]], [["a", "1"]], "intersect")
    run_op(binary, [["a", "1"]], [["a", "1"], ["b", "2"], ["c", "3"]], "union")
    run_op(binary, [["c", "3"], ["d", "4"]], [["a", "1"]], "difference")
    run_op(binary, [["a", "1"], ["a", "1"]], [["b", "2"], ["b", "2"]], "union")
    run_op(binary, [[None, "9"]], [["a", "1"], ["b", "2"]], "difference")
    run_op(
        binary,
        [["m", "1", "z"]],
        [["a", "1", "a"], ["m", "1", "a"]],
        "intersect", "a\tb\tc", "a\tb\tc")
    # The minimum false verification: left is greater, and the right side has
    # more than one group. Dropping the left row must not verify the empty set.
    text, got = blind_left(
        binary, [["z", "9"]], [["a", "1"], ["b", "2"]], "difference")
    if got != [] or "set comparison is unknown" not in text:
        raise AssertionError(text)
    print("EVIDENCE blind difference groups=2 got=%s" % got)
    text, got = blind_left(binary, [["z", "9"]], [["a", "1"]], "difference")
    if "witness:" not in text or got != []:
        raise AssertionError(text)
    print("EVIDENCE blind difference groups=1 got=%s" % got)
    text, got = blind_left(
        binary, [["z", "9"]], [["a", "1"], ["b", "2"], ["c", "3"]], "difference")
    if "set comparison is unknown" not in text or got == [["z", "9"]]:
        raise AssertionError(text)
    print("EVIDENCE blind difference groups=3 got=%s" % got)
    text, got = blind_left(
        binary,
        [["z", "9"]],
        [["a", "1"], ["a", "1"], ["b", "2"], ["b", "2"]],
        "difference")
    if "set comparison is unknown" not in text:
        raise AssertionError(text)
    text, got = blind_left(
        binary, [["z", None]], [["a", "1"], ["b", None]], "difference")
    if "set comparison is unknown" not in text or got == [["z", None]]:
        raise AssertionError(text)
    text, got = blind_left(
        binary,
        [["z", "9", "tail"]],
        [["a", "1", "x"], ["m", "2", "y"]],
        "difference", "a\tb\tc")
    if "set comparison is unknown" not in text:
        raise AssertionError(text)
    # The mirror still follows the oracle when the right side ends first.
    run_op(binary, [["a", "1"], ["b", "2"], ["z", "9"]], [["m", "4"]], "union")
    print("EVIDENCE eof-order normal verified and blind refused got=%s" % got)


def test_downstream(binary):
    directory = tempfile.mkdtemp(prefix="cs764-set-down-")
    left_path = os.path.join(directory, "left.tsv")
    right_path = os.path.join(directory, "right.tsv")
    out_path = os.path.join(directory, "out.tsv")
    write_tsv(left_path, [["a", "1"], ["b", "2"]], "a\tb")
    write_tsv(right_path, [["a", "1"]], "a\tb")
    proc = run(binary, [
        "set-downstream", left_path, right_path, out_path, "union", "sort", "0",
    ])
    text = proc.stdout + proc.stderr
    if proc.returncode != 0:
        raise AssertionError(text)
    got = read_rows(out_path)
    if got != [["a", "1"], ["b", "2"]]:
        raise AssertionError(got)
    if "verified=1" not in text:
        raise AssertionError(text)
    proc = run(binary, [
        "set-downstream", left_path, right_path, out_path, "union", "count", "0",
    ])
    text = proc.stdout + proc.stderr
    if proc.returncode != 0:
        raise AssertionError(text)
    got = read_rows(out_path)
    if got != [["a", "1"], ["b", "1"]]:
        raise AssertionError(got)
    write_tsv(left_path, [], "a\tb")
    write_tsv(right_path, [], "a\tb")
    proc = run(binary, [
        "set-downstream", left_path, right_path, out_path, "intersect", "sort", "5",
    ])
    text = proc.stdout + proc.stderr
    if proc.returncode == 0 or "invalid sort key" not in text or "LIVE before=0 after=0" not in text:
        raise AssertionError(text)
    print("EVIDENCE downstream sort count and empty schema")


def test_budget(small):
    long_text = "x" * 1400
    for op in OPS:
        info, got = run_op(
            small,
            [["a", long_text], ["b", "y" * 1400]],
            [["c", "z"]],
            op, alloc=True)
        if got != oracle([["a", long_text], ["b", "y" * 1400]], [["c", "z"]], op):
            raise AssertionError(got)
        if int(info["peak"]) > 4096 or info["temps"] != "0" or info["live"] != "0":
            raise AssertionError(info)
        print("EVIDENCE long %s peak=%s alloc=%s held=%s spills=%s budget=%s" % (
            op, info["peak"], info["alloc_peak"], info["held_peak"],
            info["spills"], info["budget"]))
    rows = [["k%02d" % i, "v%02d" % (39 - i)] for i in range(40)]
    info = run_op(small, list(reversed(rows)), list(reversed(rows)), "union",
                  mode="sort", alloc=True)[0]
    if int(info["left_runs"]) < 1 or int(info["right_runs"]) < 1:
        raise AssertionError(info)
    if info["spills"] != "0":
        raise AssertionError(info)
    print("EVIDENCE set-sort left_runs=%s right_runs=%s peak=%s spills=%s" % (
        info["left_runs"], info["right_runs"], info["peak"], info["spills"]))
    for opaque in ("left", "right", "both", "need-left", "need-both", "stuck-right", "stuck-both"):
        got = run_op(small, [["a", "L"]], [["b", "R"]], "union", opaque=opaque)[1]
        if got != [["a", "L"], ["b", "R"]]:
            raise AssertionError("%s %s" % (opaque, got))


def test_exercise(binary):
    directory = tempfile.mkdtemp(prefix="cs764-set-ex-")
    left_path = os.path.join(directory, "left.tsv")
    right_path = os.path.join(directory, "right.tsv")
    write_tsv(left_path, [["a", "1"], ["c", "3"]], "a\tb")
    write_tsv(right_path, [["b", "2"], ["c", "3"]], "a\tb")
    for op in OPS:
        proc = run(binary, ["set-exercise", left_path, right_path, op])
        text = proc.stdout + proc.stderr
        if proc.returncode != 0:
            raise AssertionError(text)
        if "rerun=1" not in text or "interleave=1" not in text or "eof=1" not in text:
            raise AssertionError(text)
        if "records=0" not in text or "joins=0" not in text or "temps=0" not in text:
            raise AssertionError(text)
    early = run_op(binary, [["a", "1"], ["c", "3"]], [["b", "2"]], "union", limit="1")[0]
    if early["rows"] != "1" or early["verified"] != "0":
        raise AssertionError(early)
    print("EVIDENCE exercise rerun interleave repeated-eof early-stop")


def line_fields(text, prefix):
    for line in text.splitlines():
        if line.startswith(prefix):
            return fields(line)
    return None


def test_cleanup(small, binary):
    directory = tempfile.mkdtemp(prefix="cs764-set-clean-")
    left_path = os.path.join(directory, "left.tsv")
    right_path = os.path.join(directory, "right.tsv")
    out_path = os.path.join(directory, "out.tsv")
    tables = {
        "union": ([["a", "L"], ["c", "L"]], [["b", "R"], ["d", "R"]]),
        "intersect": ([["a", "1"], ["c", "3"]], [["a", "1"], ["b", "2"]]),
        "difference": ([["a", "L"], ["c", "L"]], [["b", "R"]]),
    }
    for op, (left, right) in tables.items():
        for side in ("left", "right"):
            for point in ("init", "next", "next-after"):
                write_tsv(left_path, left, "a\tb")
                write_tsv(right_path, right, "a\tb")
                if os.path.exists(out_path):
                    os.remove(out_path)
                proc = run(small, [
                    "set-child-fail", left_path, right_path, out_path, side, point, op,
                ])
                text = proc.stdout + proc.stderr
                if proc.returncode == 0:
                    raise AssertionError(text)
                child = line_fields(text, "CHILD ")
                summary = line_fields(text, "SUMMARY ")
                verified = line_fields(text, "VERIFIED ")
                iters = line_fields(text, "ITERS ")
                if child is None or child["kind"] != op or child["side"] != side or child["point"] != point:
                    raise AssertionError(text)
                rows = int(child["rows"])
                if point == "init":
                    if rows != 0 or summary["present"] != "0" or "child init failed" not in text:
                        raise AssertionError(text)
                elif point == "next":
                    if rows != 0 or len(read_rows(out_path)) != 0 or "child next failed" not in text:
                        raise AssertionError(text)
                else:
                    if rows < 1 or len(read_rows(out_path)) != rows or "child next failed" not in text:
                        raise AssertionError(text)
                if point != "init":
                    recover = line_fields(text, "RECOVER ")
                    if recover is None or recover["threw"] != "1":
                        raise AssertionError(text)
                    if summary["present"] != "1" or summary["failed"] != "1" or summary["complete"] != "0":
                        raise AssertionError(text)
                if verified["iterator"] != "0" or verified["plan"] != "0":
                    raise AssertionError(text)
                if "LIVE before=0 after=0" not in text or "TEMPS 0" not in text:
                    raise AssertionError(text)
                if iters["join_before"] != "0" or iters["join_after"] != "0":
                    raise AssertionError(text)
                if iters["sort_before"] != "0" or iters["sort_after"] != "0":
                    raise AssertionError(text)
                print("EVIDENCE child op=%s side=%s point=%s rows=%d failed=%s" % (
                    op, side, point, rows,
                    "absent" if summary["present"] == "0" else summary["failed"]))
    write_tsv(left_path, [["a", "L"], ["c", "L"]], "a\tb")
    write_tsv(right_path, [["b", "R"]], "a\tb")
    for skip, min_rows in (("0", 0), ("1", 1)):
        proc = run(small, [
            "set-output-fail", left_path, right_path, out_path, "union", skip,
        ])
        text = proc.stdout + proc.stderr
        output = line_fields(text, "OUTPUT ")
        if "bad_alloc" not in text or "TEMPS 0" not in text or "LIVE before=0 after=0" not in text:
            raise AssertionError(text)
        if output is None or output["kind"] != "union" or int(output["rows"]) < min_rows:
            raise AssertionError(text)
        if min_rows and len(read_rows(out_path)) != int(output["rows"]):
            raise AssertionError(text)
        print("EVIDENCE output-fail union skip=%s rows=%s" % (skip, output["rows"]))
    proc = run(binary, ["set-alloc-scan", left_path, right_path, "union"])
    text = proc.stdout + proc.stderr
    if proc.returncode != 0:
        raise AssertionError(text)
    scan = line_fields(text, "ALLOCSCAN ")
    if scan is None or scan["cleaned"] != "1":
        raise AssertionError(text)
    if scan["tracked"] == "1" and int(scan["failures"]) < 1:
        raise AssertionError(text)
    if scan["tracked"] == "0":
        print("EVIDENCE alloc-scan tracked=0 operator-new scan not run")
    else:
        print("EVIDENCE alloc-scan failures=%s cleaned=1" % scan["failures"])


def main():
    work = tempfile.mkdtemp(prefix="cs764-set-build-")
    default_binary = compile_driver(os.path.join(work, "default"))
    small_binary = compile_driver(os.path.join(work, "small"), 4096, 128)
    case("shapes", lambda: test_shapes(default_binary))
    case("reject", lambda: test_reject(default_binary))
    case("tail", lambda: test_tail(default_binary))
    case("big", lambda: test_big(default_binary))
    case("faults", lambda: test_faults(default_binary))
    case("eof-order", lambda: test_eof_order(default_binary))
    case("downstream", lambda: test_downstream(default_binary))
    case("budget", lambda: test_budget(small_binary))
    case("exercise", lambda: test_exercise(default_binary))
    case("cleanup", lambda: test_cleanup(small_binary, default_binary))
    print("set-operation tests passed=%d failed=%d" % (PASSED, FAILED))
    return 0 if FAILED == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
