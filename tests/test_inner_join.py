#!/usr/bin/env python3
"""INNER merge join checked against a full-row Python oracle.

The oracle is a Counter of complete output rows, including duplicates.
Pair order is also checked: each left row is paired with the matching
right rows in their input order.
"""

import collections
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


def read_rows(path):
    rows = []
    with open(path, "r", encoding="ascii") as handle:
        for line in handle:
            line = line.rstrip("\n")
            if line == "":
                continue
            rows.append([None if cell == "\\N" else cell for cell in line.split("\t")])
    return rows


def cell_key(row, keys):
    return tuple((0, "") if row[i] is None else (1, row[i]) for i in keys)


def null_key(row, keys):
    return any(row[i] is None for i in keys)


def oracle(left, right, left_keys, right_keys):
    """Left-major INNER join. NULL in any key column matches nothing."""
    out = []
    i = 0
    j = 0
    while i < len(left) and j < len(right):
        left_key = cell_key(left[i], left_keys)
        right_key = cell_key(right[j], right_keys)
        if left_key < right_key:
            i += 1
            continue
        if left_key > right_key:
            j += 1
            continue
        j2 = j + 1
        while j2 < len(right) and cell_key(right[j2], right_keys) == right_key:
            j2 += 1
        i2 = i + 1
        while i2 < len(left) and cell_key(left[i2], left_keys) == left_key:
            i2 += 1
        if not null_key(left[i], left_keys) and not null_key(right[j], right_keys):
            for a in range(i, i2):
                for b in range(j, j2):
                    out.append(left[a] + right[b])
        i = i2
        j = j2
    return out


def show(title, rows):
    print("EVIDENCE %s" % title)
    if not rows:
        print("(no rows)")
    for row in rows:
        print("\t".join("\\N" if cell is None else cell for cell in row))


def execute(binary, left, right, left_keys, right_keys, header_l, header_r,
            mode="scan", limit="all", command="join-tsv", opaque=""):
    directory = tempfile.mkdtemp(prefix="cs764-join-case-")
    left_path = os.path.join(directory, "left.tsv")
    right_path = os.path.join(directory, "right.tsv")
    out_path = os.path.join(directory, "out.tsv")
    write_tsv(left_path, left, header_l)
    write_tsv(right_path, right, header_r)
    keys_l = ",".join(str(k) for k in left_keys)
    keys_r = ",".join(str(k) for k in right_keys)
    args = [command, left_path, right_path, out_path, keys_l, keys_r, mode, limit]
    if opaque:
        args.append(opaque)
    proc = run(binary, args)
    return proc, read_rows(out_path) if os.path.exists(out_path) else []


def expect_rows(binary, left, right, left_keys, right_keys, header_l, header_r,
                mode="scan", limit="all", command="join-tsv", opaque=""):
    proc, got = execute(
        binary, left, right, left_keys, right_keys, header_l, header_r, mode, limit,
        command, opaque)
    if proc.returncode != 0:
        raise AssertionError(proc.stdout + proc.stderr)
    info = fields(result_line(proc.stdout))
    oracle_left = left
    oracle_right = right
    if mode == "sort":
        oracle_left = sorted(left, key=lambda row: cell_key(row, left_keys))
        oracle_right = sorted(right, key=lambda row: cell_key(row, right_keys))
    expected = oracle(oracle_left, oracle_right, left_keys, right_keys)
    if limit != "all":
        expected = expected[:int(limit)]
    if got != expected:
        raise AssertionError("rows differ\n got %s\n want %s" % (got, expected))
    if collections.Counter(tuple(row) for row in got) != collections.Counter(
            tuple(row) for row in expected):
        raise AssertionError("counter mismatch")
    if info["temps"] != "0" or info["live"] != "0":
        raise AssertionError(info)
    if limit == "all" and info["verified"] != "1":
        raise AssertionError("witness not verified: %s" % info)
    if limit != "all" and info["verified"] != "0":
        raise AssertionError("early stop was verified: %s" % info)
    budget = int(info["budget"])
    if int(info["peak"]) > budget:
        raise AssertionError("ledger over budget %s" % info)
    return info, got


def test_shapes(binary):
    h2 = "a\tb"
    h3 = "a\tb\tc"
    both_empty, _ = expect_rows(binary, [], [], [0], [0], "a", "a")
    if both_empty["rows"] != "0":
        raise AssertionError(both_empty)
    expect_rows(binary, [], [["a", "1"]], [0], [0], "a", "a\tb")
    expect_rows(binary, [["a", "1"]], [], [0], [0], "a\tb", "a")
    expect_rows(binary, [["a", "1"]], [["a", "x"]], [0], [0], h2, h2)
    expect_rows(binary, [["a", "1"]], [["b", "x"]], [0], [0], h2, h2)
    expect_rows(binary, [["a", "1"]], [["a", "x"], ["a", "y"]], [0], [0], h2, h2)
    expect_rows(binary, [["a", "1"], ["a", "2"]], [["a", "x"]], [0], [0], h2, h2)
    many_info, many = expect_rows(
        binary,
        [["k", "a"], ["k", "b"]],
        [["k", "x"], ["k", "y"]],
        [0], [0], h2, h2)
    show("many-to-many", many)
    if many_info["rows"] != "4":
        raise AssertionError(many)
    expect_rows(
        binary,
        [["k", "a"], ["k", "a"]],
        [["k", "a"], ["k", "a"]],
        [0], [0], h2, h2)
    expect_rows(
        binary,
        [["1", "a", "p"], ["1", "b", "q"], ["2", "a", "r"]],
        [["a", "1", "x"], ["b", "1", "y"], ["a", "2", "z"]],
        [0, 1], [1, 0], h3, h3)
    expect_rows(
        binary,
        [["k", "a"], ["m", "a"], ["z", "b"]],
        [["q", "a"], ["p", "b"]],
        [1, 0], [1, 0], h2, h2)
    expect_rows(
        binary,
        [["z", "a"], ["y", "b"]],
        [["a", "1"], ["b", "2"]],
        [1], [0], h2, h2)
    null_info, null_rows = expect_rows(
        binary,
        [[None, "keep"], ["a", None]],
        [[None, "no"], ["a", "yes"]],
        [0], [0], h2, h2)
    show("null-key", null_rows)
    if null_rows != [["a", None, "a", "yes"]]:
        raise AssertionError(null_rows)
    expect_rows(binary, [["01", "a"]], [["1", "b"]], [0], [0], h2, h2)
    expect_rows(
        binary,
        [["1", "a", "L"], ["1", "b", "R"]],
        [["1", "a", "x"], ["1", "b", "y"]],
        [0, 1], [0, 1], h3, h3)
    expect_rows(
        binary,
        [["a", "1"], ["m", "2"], ["z", "3"]],
        [["m", "x"]],
        [0], [0], h2, h2)


def test_reject_and_unsorted(binary):
    directory = tempfile.mkdtemp(prefix="cs764-join-bad-")
    path = os.path.join(directory, "t.tsv")
    write_tsv(path, [], "a\tb")
    proc = run(binary, [
        "join-tsv", path, path, os.path.join(directory, "out.tsv"),
        "5", "5", "scan", "all",
    ])
    if proc.returncode == 0 or "invalid join key" not in proc.stdout:
        raise AssertionError(proc.stdout)
    if "TEMPS 0" not in proc.stdout:
        raise AssertionError(proc.stdout)
    write_tsv(path, [["c"], ["a"]], "k")
    proc = run(binary, [
        "join-tsv", path, path, os.path.join(directory, "out.tsv"),
        "0", "0", "scan", "all",
    ])
    if proc.returncode == 0 or "join input is not sorted" not in proc.stdout:
        raise AssertionError(proc.stdout)
    if "TEMPS 0" not in proc.stdout:
        raise AssertionError(proc.stdout)


def test_faults(binary):
    faults = {
        "drop": ([[ "a", "L" ]], [[ "a", "R" ]], [0], [0], "a\tb", "a\tb"),
        "dup": ([[ "a", "L" ]], [[ "a", "R" ]], [0], [0], "a\tb", "a\tb"),
        "mutate": ([[ "a", "L" ]], [[ "a", "R" ]], [0], [0], "a\tb", "a\tb"),
        "null": ([[ None, "L" ]], [[ None, "R" ]], [0], [0], "a\tb", "a\tb"),
        "first": (
            [["1", "a", "L"], ["1", "b", "R"]],
            [["1", "a", "X"], ["1", "b", "Y"]],
            [0, 1], [0, 1], "a\tb\tc", "a\tb\tc"),
        "cross": (
            [["1", "L"], ["2", "R"]],
            [["1", "X"], ["2", "Y"]],
            [0], [0], "a\tb", "a\tb"),
        "skip": (
            [["a", "L1"], ["a", "L2"]],
            [["a", "R1"], ["a", "R2"]],
            [0], [0], "a\tb", "a\tb"),
        "dropload": (
            [["a", "L1"], ["a", "L2"]],
            [["a", "R1"], ["a", "R2"]],
            [0], [0], "a\tb", "a\tb"),
        "preskip": (
            [["k", "a"], ["k", "b"]],
            [["k", "x"], ["k", "y"]],
            [0], [0], "a\tb", "a\tb"),
    }
    for name, args in faults.items():
        directory = tempfile.mkdtemp(prefix="cs764-join-fault-")
        left_path = os.path.join(directory, "left.tsv")
        right_path = os.path.join(directory, "right.tsv")
        out_path = os.path.join(directory, "out.tsv")
        write_tsv(left_path, args[0], args[4])
        write_tsv(right_path, args[1], args[5])
        proc = run(binary, [
            "join-fault", left_path, right_path, out_path,
            ",".join(str(k) for k in args[2]),
            ",".join(str(k) for k in args[3]),
            name,
        ])
        if proc.returncode == 0 or "witness: join" not in proc.stdout:
            raise AssertionError("%s did not fail the witness\n%s" % (name, proc.stdout))
        if "TEMPS 0" not in proc.stdout:
            raise AssertionError("%s leaked temps\n%s" % (name, proc.stdout))


def test_scale(default_binary, small_binary):
    info, _ = expect_rows(
        default_binary,
        [["k", "a"], ["k", "b"]],
        [["k", "x"], ["k", "y"], ["k", "z"]],
        [0], [0], "a\tb", "a\tb", command="join-tsv-alloc")
    if info["spills"] != "0":
        raise AssertionError("default budget spilled %s" % info)
    if info["alloc_tracked"] == "1" and int(info["alloc_peak"]) > int(info["budget"]):
        raise AssertionError(info)
    print("EVIDENCE join-memory peak=%s alloc_peak=%s spills=%s budget=%s alloc_tracked=%s" % (
        info["peak"], info["alloc_peak"], info["spills"], info["budget"], info["alloc_tracked"]))
    # Upstream sort is the child. A small budget has to spill that sort.
    left = [["k%02d" % i, "v"] for i in range(40, 0, -1)]
    right = [["k%02d" % i, "r"] for i in range(0, 40)]
    info, _ = expect_rows(
        small_binary, left, right, [0], [0], "a\tb", "a\tb", mode="sort")
    if int(info["left_runs"]) < 1 or int(info["right_runs"]) < 1:
        raise AssertionError("sort did not spill %s" % info)
    if int(info["peak"]) > int(info["budget"]):
        raise AssertionError(info)
    # One duplicated right group is larger than the join budget.
    payload = "p" * 80
    group = [["k", payload, "n%02d" % i] for i in range(30)]
    info, got = expect_rows(
        small_binary,
        [["k", "L", "1"], ["k", "L", "2"]],
        group,
        [0], [0], "a\tb\tc", "a\tb\tc", command="join-tsv-alloc")
    if int(info["spills"]) < 1:
        raise AssertionError("join did not spill %s" % info)
    if int(info["peak"]) > int(info["budget"]):
        raise AssertionError(info)
    if info["alloc_tracked"] == "1":
        if int(info["alloc_peak"]) > int(info["budget"]):
            raise AssertionError("alloc peak %s" % info)
        if int(info["alloc_peak"]) <= 0:
            raise AssertionError(info)
    if len(got) != 60:
        raise AssertionError(len(got))
    print("EVIDENCE join-spill peak=%s alloc_peak=%s spills=%s budget=%s alloc_tracked=%s" % (
        info["peak"], info["alloc_peak"], info["spills"], info["budget"], info["alloc_tracked"]))
    # 200 x 200 pairs exist. Stopping at 3 must not build them.
    huge_l = [["k", "L%03d" % i] for i in range(200)]
    huge_r = [["k", "R%03d" % i] for i in range(200)]
    info, got = expect_rows(
        default_binary, huge_l, huge_r, [0], [0], "a\tb", "a\tb", limit="3")
    if info["rows"] != "3" or info["verified"] != "0":
        raise AssertionError(info)
    if int(info["held"]) >= 1000:
        raise AssertionError("held %s looks like the full cartesian" % info)
    if got != oracle(huge_l, huge_r, [0], [0])[:3]:
        raise AssertionError(got)


def test_reserve(small_binary):
    """One long left field and a growing right group. Spill before the
    output row overlaps the retained group, for every listed size."""
    left = [["k", "z" * 600]]
    for count in (20, 21, 22, 23, 24, 25, 30):
        right = [["k", "r%02d" % i] for i in range(count)]
        info, got = expect_rows(
            small_binary, left, right, [0], [0], "a\tb", "a\tb",
            command="join-tsv-alloc")
        if len(got) != count:
            raise AssertionError("N=%d rows %d" % (count, len(got)))
        if int(info["peak"]) > int(info["budget"]):
            raise AssertionError("N=%d ledger %s" % (count, info))
        if info["alloc_tracked"] == "1":
            if int(info["alloc_peak"]) > int(info["budget"]):
                raise AssertionError("N=%d alloc %s" % (count, info))
            if int(info["alloc_peak"]) < int(info["peak"]):
                raise AssertionError("N=%d alloc below ledger %s" % (count, info))
        print("EVIDENCE reserve N=%d peak=%s alloc_peak=%s spills=%s budget=%s alloc_tracked=%s" % (
            count, info["peak"], info["alloc_peak"], info["spills"],
            info["budget"], info["alloc_tracked"]))


def test_left_handoff(small_binary):
    """A later left row can be much larger than the one used to admit the group."""
    long_text = "z" * 600
    positions = (
        ("start", [["k", long_text], ["k", "short"]]),
        ("middle", [["k", "short"], ["k", long_text], ["k", "short"]]),
        ("end", [["k", "short"], ["k", long_text]]),
    )
    for place, left in positions:
        for count in (20, 21, 22, 23, 24, 25, 30):
            right = [["k", "r%02d" % i] for i in range(count)]
            info, got = expect_rows(
                small_binary, left, right, [0], [0], "a\tb", "a\tb",
                command="join-tsv-alloc")
            if len(got) != len(left) * count:
                raise AssertionError("%s N=%d rows %d" % (place, count, len(got)))
            if int(info["peak"]) > int(info["budget"]) or info["temps"] != "0" or info["live"] != "0":
                raise AssertionError("%s N=%d %s" % (place, count, info))
            if info["alloc_tracked"] == "1":
                if int(info["alloc_peak"]) > int(info["budget"]):
                    raise AssertionError("%s N=%d alloc %s" % (place, count, info))
                if int(info["alloc_peak"]) < int(info["peak"]):
                    raise AssertionError("%s N=%d alloc below ledger %s" % (place, count, info))
            print("EVIDENCE left-%s N=%d peak=%s alloc_peak=%s spills=%s budget=%s temps=%s live=%s" % (
                place, count, info["peak"], info["alloc_peak"], info["spills"],
                info["budget"], info["temps"], info["live"]))


def check_budget(info, got, rows):
    if len(got) != rows:
        raise AssertionError("rows %d info %s" % (len(got), info))
    if int(info["peak"]) > int(info["budget"]) or info["temps"] != "0" or info["live"] != "0":
        raise AssertionError(info)
    if info["alloc_tracked"] == "1":
        if int(info["alloc_peak"]) > int(info["budget"]):
            raise AssertionError(info)
        if int(info["alloc_peak"]) < int(info["peak"]):
            raise AssertionError("alloc below ledger %s" % info)


def test_unknown_peek(small_binary):
    """Sources that do not override peekNext. The size is unknown before the row is read."""
    h2 = "a\tb"
    long_text = "z" * 600
    case_a_left = [["k", "short"], ["k", long_text]]
    case_a_right = [["k", "r%02d" % i] for i in range(30)]
    case_b_left = [["k", "L"]]
    case_b_right = [["k", "r%02d" % i] for i in range(40)]

    direct_a, rows_a = expect_rows(
        small_binary, case_a_left, case_a_right, [0], [0], h2, h2,
        command="join-tsv-alloc")
    check_budget(direct_a, rows_a, 60)
    if direct_a["peak"] != "3960":
        raise AssertionError("known left handoff changed %s" % direct_a)
    print("EVIDENCE unknown-direct-left rows=%s peak=%s spills=%s budget=%s temps=%s live=%s" % (
        direct_a["rows"], direct_a["peak"], direct_a["spills"], direct_a["budget"],
        direct_a["temps"], direct_a["live"]))

    direct_b, rows_b = expect_rows(
        small_binary, case_b_left, case_b_right, [0], [0], h2, h2,
        command="join-tsv-alloc")
    check_budget(direct_b, rows_b, 40)
    if direct_b["peak"] != "4072":
        raise AssertionError("known right group changed %s" % direct_b)
    print("EVIDENCE unknown-direct-right rows=%s peak=%s spills=%s budget=%s temps=%s live=%s" % (
        direct_b["rows"], direct_b["peak"], direct_b["spills"], direct_b["budget"],
        direct_b["temps"], direct_b["live"]))

    for mode in ("scan", "sort"):
        for opaque in ("left", "right", "both"):
            info, got = expect_rows(
                small_binary, case_a_left, case_a_right, [0], [0], h2, h2,
                mode=mode, command="join-tsv-alloc", opaque=opaque)
            check_budget(info, got, 60)
            print("EVIDENCE unknown-A mode=%s opaque=%s rows=%s peak=%s alloc_peak=%s spills=%s budget=%s temps=%s live=%s" % (
                mode, opaque, info["rows"], info["peak"], info["alloc_peak"],
                info["spills"], info["budget"], info["temps"], info["live"]))
            info, got = expect_rows(
                small_binary, case_b_left, case_b_right, [0], [0], h2, h2,
                mode=mode, command="join-tsv-alloc", opaque=opaque)
            check_budget(info, got, 40)
            print("EVIDENCE unknown-B mode=%s opaque=%s rows=%s peak=%s alloc_peak=%s spills=%s budget=%s temps=%s live=%s" % (
                mode, opaque, info["rows"], info["peak"], info["alloc_peak"],
                info["spills"], info["budget"], info["temps"], info["live"]))

    for mode in ("scan", "sort"):
        for opaque in ("left", "right", "both"):
            info, got = expect_rows(
                small_binary, [], [], [0], [0], "a", "a",
                mode=mode, command="join-tsv-alloc", opaque=opaque)
            check_budget(info, got, 0)
            info, got = expect_rows(
                small_binary, [], [["k", "only"]], [0], [0], h2, h2,
                mode=mode, command="join-tsv-alloc", opaque=opaque)
            check_budget(info, got, 0)
            info, got = expect_rows(
                small_binary, [["k", "only"]], [], [0], [0], h2, h2,
                mode=mode, command="join-tsv-alloc", opaque=opaque)
            check_budget(info, got, 0)
            info, got = expect_rows(
                small_binary,
                [["k", "a"], ["k", "a"]],
                [["k", "x"], ["k", "x"]],
                [0], [0], h2, h2,
                mode=mode, command="join-tsv-alloc", opaque=opaque)
            check_budget(info, got, 4)
            varied_left = [["k", "short"], ["k", long_text], ["k", "s2"]]
            varied_right = [["k", "r00"], ["k", long_text], ["k", "r02"]]
            info, got = expect_rows(
                small_binary, varied_left, varied_right, [0], [0], h2, h2,
                mode=mode, command="join-tsv-alloc", opaque=opaque)
            check_budget(info, got, 9)

    directory = tempfile.mkdtemp(prefix="cs764-join-opaque-key-")
    path = os.path.join(directory, "t.tsv")
    write_tsv(path, [], "a\tb")
    proc = run(small_binary, [
        "join-tsv", path, path, os.path.join(directory, "out.tsv"),
        "5", "5", "scan", "all", "both",
    ])
    if proc.returncode == 0 or "invalid join key" not in proc.stdout:
        raise AssertionError(proc.stdout)
    if "TEMPS 0" not in proc.stdout:
        raise AssertionError(proc.stdout)
    print("EVIDENCE unknown-schema opaque columnCount rejected key 5")


def test_spill_output_fail(small_binary):
    payload = "p" * 80
    directory = tempfile.mkdtemp(prefix="cs764-join-outfail-")
    left_path = os.path.join(directory, "left.tsv")
    right_path = os.path.join(directory, "right.tsv")
    out_path = os.path.join(directory, "out.tsv")
    write_tsv(left_path, [["k", "L"]], "a\tb")
    write_tsv(right_path, [["k", payload] for _ in range(30)], "a\tb")
    proc = run(small_binary, [
        "join-output-fail", left_path, right_path, out_path, "0", "0",
    ])
    text = proc.stdout + proc.stderr
    if "bad_alloc" not in text or "TEMPS 0" not in text:
        raise AssertionError(text)
    if "LIVE before=0 after=0" not in text:
        raise AssertionError(text)
    if "spills=0" in text:
        raise AssertionError("output failed before the group spilled\n%s" % text)
    for line in text.splitlines():
        if line.startswith("LIVE "):
            print("EVIDENCE spill-output-fail %s" % line)


def test_alloc_identity(default_binary):
    """The same rows, scanned or sorted, short or long, must be in the join peak."""
    cases = (
        ("short", [["k", "a"]], [["k", "b"], ["k", "c"]]),
        ("long", [["k", "z" * 600]], [["k", "r00"], ["k", "r01"]]),
    )
    seen = {}
    for label, left, right in cases:
        for mode in ("scan", "sort"):
            info, _ = expect_rows(
                default_binary, left, right, [0], [0], "a\tb", "a\tb",
                mode=mode, command="join-tsv-alloc")
            if info["spills"] != "0":
                raise AssertionError("%s %s spilled %s" % (label, mode, info))
            if info["alloc_tracked"] == "1":
                if int(info["alloc_peak"]) < int(info["peak"]):
                    raise AssertionError("%s %s alloc below ledger %s" % (label, mode, info))
                if int(info["alloc_peak"]) > int(info["budget"]):
                    raise AssertionError(info)
            seen[(label, mode)] = info
            print("EVIDENCE alloc %s %s peak=%s alloc_peak=%s spills=%s alloc_tracked=%s" % (
                label, mode, info["peak"], info["alloc_peak"], info["spills"],
                info["alloc_tracked"]))
    if seen[("short", "scan")]["alloc_tracked"] == "1":
        for mode in ("scan", "sort"):
            short_peak = int(seen[("short", mode)]["alloc_peak"])
            long_peak = int(seen[("long", mode)]["alloc_peak"])
            if long_peak <= short_peak:
                raise AssertionError("%s long %d short %d" % (mode, long_peak, short_peak))


def test_io(small_binary):
    payload = "p" * 80
    group = [["k", payload] for _ in range(30)]
    left = [["k", "L"]]
    directory = tempfile.mkdtemp(prefix="cs764-join-io-")
    left_path = os.path.join(directory, "left.tsv")
    right_path = os.path.join(directory, "right.tsv")
    out_path = os.path.join(directory, "out.tsv")
    write_tsv(left_path, left, "a\tb")
    write_tsv(right_path, group, "a\tb")
    for mode, text in (("write", "cannot write run"), ("read", "cannot read run"), ("dir", "bad_alloc")):
        proc = run(small_binary, [
            "join-io", left_path, right_path, out_path, "0", "0", mode,
        ])
        if proc.returncode == 0 or text not in proc.stdout:
            raise AssertionError("%s\n%s" % (mode, proc.stdout))
        if "TEMPS 0" not in proc.stdout:
            raise AssertionError("%s leaked\n%s" % (mode, proc.stdout))


def main():
    work = tempfile.mkdtemp(prefix="cs764-join-build-")
    default_binary = compile_driver(os.path.join(work, "default"))
    small_binary = compile_driver(os.path.join(work, "small"), 4096, 128)
    case("shapes", lambda: test_shapes(default_binary))
    case("reject_and_unsorted", lambda: test_reject_and_unsorted(default_binary))
    case("witness_faults", lambda: test_faults(default_binary))
    case("scale", lambda: test_scale(default_binary, small_binary))
    case("output_reserve", lambda: test_reserve(small_binary))
    case("left_handoff", lambda: test_left_handoff(small_binary))
    case("unknown_peek", lambda: test_unknown_peek(small_binary))
    case("spill_output_fail", lambda: test_spill_output_fail(small_binary))
    case("alloc_identity", lambda: test_alloc_identity(default_binary))
    case("io_and_directory", lambda: test_io(small_binary))
    print("inner-join tests passed=%d failed=%d" % (PASSED, FAILED))
    return 0 if FAILED == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
