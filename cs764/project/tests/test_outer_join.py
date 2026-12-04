#!/usr/bin/env python3
"""LEFT, RIGHT, and FULL outer merge joins against a full-row oracle.

NULL keys do not match. Matched rows are tracked by index, and the
comparison is a Counter of complete rows, so duplicate unmatched rows stay.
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
KINDS = ("left", "right", "full")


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


def oracle(left, right, left_keys, right_keys, kind, left_cols, right_cols):
    """Merge order. Equal NULL keys are passed on the left, then the right."""
    out = []
    i = 0
    j = 0

    def emit_left(index):
        out.append(left[index] + [None] * right_cols)

    def emit_right(index):
        out.append([None] * left_cols + right[index])

    while i < len(left) and j < len(right):
        left_k = cell_key(left[i], left_keys)
        right_k = cell_key(right[j], right_keys)
        matched = (
            left_k == right_k
            and not null_key(left[i], left_keys)
            and not null_key(right[j], right_keys)
        )
        if matched:
            i2 = i + 1
            while i2 < len(left) and cell_key(left[i2], left_keys) == left_k:
                i2 += 1
            j2 = j + 1
            while j2 < len(right) and cell_key(right[j2], right_keys) == right_k:
                j2 += 1
            for a in range(i, i2):
                for b in range(j, j2):
                    out.append(left[a] + right[b])
            i = i2
            j = j2
            continue
        if left_k < right_k or left_k == right_k:
            if kind in ("left", "full"):
                emit_left(i)
            i += 1
            continue
        if kind in ("right", "full"):
            emit_right(j)
        j += 1
    while i < len(left):
        if kind in ("left", "full"):
            emit_left(i)
        i += 1
    while j < len(right):
        if kind in ("right", "full"):
            emit_right(j)
        j += 1
    return out


def execute(binary, left, right, left_keys, right_keys, header_l, header_r,
            kind="inner", mode="scan", limit="all", command="join-tsv-alloc",
            opaque="none"):
    directory = tempfile.mkdtemp(prefix="cs764-outer-")
    left_path = os.path.join(directory, "left.tsv")
    right_path = os.path.join(directory, "right.tsv")
    out_path = os.path.join(directory, "out.tsv")
    write_tsv(left_path, left, header_l)
    write_tsv(right_path, right, header_r)
    proc = run(binary, [
        command, left_path, right_path, out_path,
        ",".join(str(k) for k in left_keys),
        ",".join(str(k) for k in right_keys),
        mode, limit, opaque, kind,
    ])
    got = read_rows(out_path) if os.path.exists(out_path) else []
    return proc, got


def expect_rows(binary, left, right, left_keys, right_keys, header_l, header_r,
                kind, mode="scan", limit="all", command="join-tsv-alloc",
                opaque="none", left_cols=None, right_cols=None):
    if left_cols is None:
        left_cols = len(header_l.split("\t"))
    if right_cols is None:
        right_cols = len(header_r.split("\t"))
    proc, got = execute(
        binary, left, right, left_keys, right_keys, header_l, header_r,
        kind, mode, limit, command, opaque)
    if proc.returncode != 0:
        raise AssertionError(proc.stdout + proc.stderr)
    info = fields(result_line(proc.stdout))
    oracle_left = left
    oracle_right = right
    if mode == "sort":
        oracle_left = sorted(left, key=lambda row: cell_key(row, left_keys))
        oracle_right = sorted(right, key=lambda row: cell_key(row, right_keys))
    expected = oracle(
        oracle_left, oracle_right, left_keys, right_keys, kind, left_cols, right_cols)
    if limit != "all":
        expected = expected[:int(limit)]
    if collections.Counter(tuple(row) for row in got) != collections.Counter(
            tuple(row) for row in expected):
        raise AssertionError("%s counter\n got %s\n want %s" % (kind, got, expected))
    if limit == "all" and got != expected:
        raise AssertionError("%s order\n got %s\n want %s" % (kind, got, expected))
    if info["temps"] != "0" or info["live"] != "0":
        raise AssertionError(info)
    if limit == "all" and info["verified"] != "1":
        raise AssertionError(info)
    if limit != "all" and info["verified"] != "0":
        raise AssertionError(info)
    if int(info["peak"]) > int(info["budget"]):
        raise AssertionError(info)
    if info["alloc_tracked"] == "1":
        if int(info["alloc_peak"]) > int(info["budget"]):
            raise AssertionError(info)
        if int(info["alloc_peak"]) < int(info["peak"]):
            raise AssertionError(info)
    return info, got


def check_budget(info):
    if int(info["peak"]) > int(info["budget"]) or info["temps"] != "0" or info["live"] != "0":
        raise AssertionError(info)


def test_shapes(binary):
    h2 = "a\tb"
    h3 = "a\tb\tc"
    wide = "\t".join("c%d" % i for i in range(40))
    samples = {}
    for kind in KINDS:
        info, got = expect_rows(binary, [], [], [0], [0], "a", "a", kind)
        if got:
            raise AssertionError(got)
        expect_rows(binary, [], [["a", "R"]], [0], [0], h2, h2, kind)
        expect_rows(binary, [["a", "L"]], [], [0], [0], h2, h2, kind)
        expect_rows(binary, [["a", "L"]], [["a", "R"]], [0], [0], h2, h2, kind)
        expect_rows(binary, [["a", "L"]], [["b", "R"]], [0], [0], h2, h2, kind)
        expect_rows(
            binary,
            [["k", "a"], ["k", "a"]],
            [["k", "x"], ["k", "x"]],
            [0], [0], h2, h2, kind)
        expect_rows(
            binary,
            [["a", "L"], ["a", "L"]],
            [["b", "R"]],
            [0], [0], h2, h2, kind)
        expect_rows(
            binary,
            [["a", "only"], ["c", "mid"], ["e", "tail"]],
            [["b", "rb"], ["c", "rc"], ["d", "rd"]],
            [0], [0], h2, h2, kind)
        expect_rows(
            binary,
            [[None, "L1"], [None, "L2"], ["a", None]],
            [[None, "R1"], ["a", "yes"]],
            [0], [0], h2, h2, kind)
        expect_rows(
            binary,
            [["1", None, "L1"], ["1", None, "L2"], ["1", "a", "L3"]],
            [["1", None, "R1"], ["1", "a", "R2"]],
            [0, 1], [0, 1], h3, h3, kind)
        expect_rows(
            binary,
            [["x", "a"], ["y", "b"]],
            [["a", "qa"], ["b", "qb"]],
            [1], [0], h2, h2, kind)
        expect_rows(
            binary,
            [["01", "L"]],
            [["1", "R"]],
            [0], [0], h2, h2, kind)
        expect_rows(
            binary,
            [["a", "L"]],
            [["a", "r1", "x"], ["a", "r2", "y"], ["a", "r3", "z"]],
            [0], [0], h2, "a\tb\tc", kind)
        long_match = "m" * 300
        long_miss = "u" * 300
        expect_rows(
            binary,
            [["a", long_match], ["b", long_miss]],
            [["a", "R"], ["c", long_miss]],
            [0], [0], h2, h2, kind)
        info, got = expect_rows(
            binary, [["k", "only"]], [], [0], [0], h2, wide, kind)
        if kind in ("left", "full"):
            if len(got) != 1 or len(got[0]) != 42 or got[0][2:] != [None] * 40:
                raise AssertionError(got)
        else:
            if got:
                raise AssertionError(got)
        samples[kind] = expect_rows(
            binary,
            [["a", "Ann"], ["c", "Cat"]],
            [["a", "764"], ["b", "537"]],
            [0], [0], h2, h2, kind)[1]
    print("EVIDENCE left-outer")
    for row in samples["left"]:
        print("\t".join("\\N" if cell is None else cell for cell in row))
    print("EVIDENCE right-outer")
    for row in samples["right"]:
        print("\t".join("\\N" if cell is None else cell for cell in row))
    print("EVIDENCE full-outer")
    for row in samples["full"]:
        print("\t".join("\\N" if cell is None else cell for cell in row))
    null_rows = expect_rows(
        binary,
        [[None, "L1"], [None, "L2"]],
        [[None, "R1"], [None, "R2"]],
        [0], [0], h2, h2, "full")[1]
    print("EVIDENCE null-key-full")
    for row in null_rows:
        print("\t".join("\\N" if cell is None else cell for cell in row))
    if len(null_rows) != 4:
        raise AssertionError(null_rows)
    if any(row[1] in ("R1", "R2") and row[0] is not None for row in null_rows):
        raise AssertionError("null keys were paired %s" % null_rows)
    dup = expect_rows(
        binary,
        [["a", "same"], ["a", "same"]],
        [["z", "no"]],
        [0], [0], h2, h2, "left")[1]
    if collections.Counter(tuple(row) for row in dup)[("a", "same", None, None)] != 2:
        raise AssertionError(dup)
    print("EVIDENCE duplicate-unmatched count=2")


def test_reject(binary):
    directory = tempfile.mkdtemp(prefix="cs764-outer-bad-")
    path = os.path.join(directory, "t.tsv")
    out = os.path.join(directory, "out.tsv")
    write_tsv(path, [], "a\tb")
    for keys in (("5", "5"), ("", "0"), ("0,1", "0")):
        proc = run(binary, [
            "join-tsv", path, path, out, keys[0], keys[1], "scan", "all", "none", "left",
        ])
        text = proc.stdout + proc.stderr
        if proc.returncode == 0 or "TEMPS 0" not in text:
            raise AssertionError(text)
        if "invalid join key" not in text and "join requires a key" not in text \
                and "join key counts differ" not in text and "missing keys" not in text:
            raise AssertionError(text)
    proc = run(binary, [
        "join-tsv-alloc", path, path, out, "0", "0", "scan", "all", "noschema-right", "left",
    ])
    text = proc.stdout + proc.stderr
    # Both inputs are empty, so no pad is built. The unknown side is legal.
    if proc.returncode != 0:
        raise AssertionError(text)
    write_tsv(path, [["a", "L"]], "a\tb")
    empty = os.path.join(directory, "empty.tsv")
    write_tsv(empty, [], "a\tb")
    proc = run(binary, [
        "join-tsv", path, empty, out, "0", "0", "scan", "all", "noschema-right", "full",
    ])
    text = proc.stdout + proc.stderr
    if proc.returncode == 0 or "join schema is unknown" not in text or "TEMPS 0" not in text:
        raise AssertionError(text)
    if "LIVE before=0 after=0" not in text:
        raise AssertionError(text)
    proc = run(binary, [
        "join-tsv", path, path, out, "0", "0", "scan", "all", "none", "left-semi",
    ])
    text = proc.stdout + proc.stderr
    if proc.returncode != 0 or "verified=1" not in text or "temps=0" not in text:
        raise AssertionError(text)
    if "live=0" not in text:
        raise AssertionError(text)


def test_faults(binary):
    faults = (
        ("dropunmatch", "left", [["a", "L"], ["b", "M"]], [["z", "R"]]),
        ("dupunmatch", "left", [["a", "L"]], [["z", "R"]]),
        ("badpad", "full", [["a", "L"]], [["z", "R"]]),
        ("shortpad", "right", [["a", "L"]], [["z", "R"]]),
        ("swap", "right", [["a", "L"]], [["b", "R", "Z"]], "a\tb", "a\tb\tc"),
        ("swap", "inner", [["k", "LEFT"]], [["k", "RIGHT"]]),
        ("swap", "left", [["k", "LEFT"]], [["k", "RIGHT"]]),
        ("swap", "right", [["k", "LEFT"]], [["k", "RIGHT"]]),
        ("swap", "full", [["k", "LEFT"]], [["k", "RIGHT"]]),
        ("swap", "left", [["a", "LEFT"]], []),
        ("swap", "right", [], [["b", "RIGHT"]]),
        ("swap", "full", [["a", "PAD"]], []),
        ("swap", "full", [], [["b", "PAD"]]),
        ("droptail", "full", [["a", "L"], ["c", "tail"]], [["a", "R"], ["b", "mid"]]),
        ("null", "full", [[None, "L1"], [None, "L2"]], [[None, "R1"], [None, "R2"]]),
        ("preskip", "left", [["k", "a"], ["k", "b"], ["z", "tail"]], [["k", "x"], ["k", "y"]]),
    )
    for item in faults:
        name, kind, left, right = item[0], item[1], item[2], item[3]
        header_l = item[4] if len(item) > 4 else "a\tb"
        header_r = item[5] if len(item) > 5 else "a\tb"
        directory = tempfile.mkdtemp(prefix="cs764-outer-fault-")
        left_path = os.path.join(directory, "left.tsv")
        right_path = os.path.join(directory, "right.tsv")
        out_path = os.path.join(directory, "out.tsv")
        write_tsv(left_path, left, header_l)
        write_tsv(right_path, right, header_r)
        proc = run(binary, [
            "join-fault", left_path, right_path, out_path, "0", "0", name, kind,
        ])
        text = proc.stdout + proc.stderr
        if proc.returncode == 0 or ("witness: join" not in text and "invalid join schema" not in text):
            raise AssertionError("%s did not fail\n%s" % (name, text))
        if "TEMPS 0" not in text:
            raise AssertionError("%s leaked\n%s" % (name, text))
    print("EVIDENCE outer-faults dropunmatch dupunmatch badpad shortpad swap droptail null preskip")


def test_budget(small):
    h2 = "a\tb"
    long_text = "z" * 600
    for place, left in (
        ("start", [["k", long_text], ["k", "short"], ["m", "tail"]]),
        ("middle", [["k", "short"], ["k", long_text], ["m", "tail"]]),
        ("end", [["k", "short"], ["k", "s2"], ["m", long_text]]),
    ):
        right = [["k", "r%02d" % i] for i in range(21)]
        info, got = expect_rows(small, left, right, [0], [0], h2, h2, "left")
        if len(got) != 21 * 2 + 1:
            raise AssertionError("%s %d" % (place, len(got)))
        print("EVIDENCE outer-long-%s rows=%d peak=%s alloc_peak=%s spills=%s budget=%s temps=%s live=%s" % (
            place, len(got), info["peak"], info["alloc_peak"], info["spills"],
            info["budget"], info["temps"], info["live"]))
    payload = "p" * 80
    group = [["k", payload] for _ in range(30)]
    info, got = expect_rows(
        small,
        [["k", "L1"], ["k", "L2"], ["z", "miss"]],
        group, [0], [0], h2, h2, "full")
    if len(got) != 61 or int(info["spills"]) < 1:
        raise AssertionError(info)
    print("EVIDENCE outer-spill rows=%s peak=%s alloc_peak=%s spills=%s budget=%s temps=%s live=%s" % (
        info["rows"], info["peak"], info["alloc_peak"], info["spills"],
        info["budget"], info["temps"], info["live"]))
    left = [["k%02d" % i, "L"] for i in range(40, 0, -1)]
    right = [["k%02d" % i, "R"] for i in range(20, 60)]
    info, _ = expect_rows(small, left, right, [0], [0], h2, h2, "full", mode="sort")
    if int(info["left_runs"]) < 1 or int(info["right_runs"]) < 1:
        raise AssertionError(info)
    print("EVIDENCE outer-sort left_runs=%s right_runs=%s peak=%s spills=%s" % (
        info["left_runs"], info["right_runs"], info["peak"], info["spills"]))
    tail_right = [["a", "R"]] + [["z", "t%02d" % i] for i in range(25)]
    info, got = expect_rows(
        small, [["a", "L"]], tail_right, [0], [0], h2, h2, "full")
    if len(got) != 26:
        raise AssertionError(len(got))
    for opaque in ("left", "right", "both", "need-left", "need-both", "stuck-right", "stuck-both"):
        info, got = expect_rows(
            small,
            [["k", "short"], ["k", long_text], ["m", "tail"]],
            [["k", "r%02d" % i] for i in range(30)],
            [0], [0], h2, h2, "left", opaque=opaque)
        if len(got) != 61:
            raise AssertionError("%s %d" % (opaque, len(got)))
        print("EVIDENCE outer-peek %s rows=%d peak=%s alloc_peak=%s spills=%s temps=%s live=%s" % (
            opaque, len(got), info["peak"], info["alloc_peak"], info["spills"],
            info["temps"], info["live"]))
    info, got = expect_rows(
        small,
        [["k", "a"], ["k", "b"], ["m", "tail"]],
        [["k", "x"], ["k", "y"]],
        [0], [0], h2, h2, "full", limit="2")
    if info["rows"] != "2" or info["verified"] != "0":
        raise AssertionError(info)


def test_cleanup(small):
    directory = tempfile.mkdtemp(prefix="cs764-outer-clean-")
    left_path = os.path.join(directory, "left.tsv")
    right_path = os.path.join(directory, "right.tsv")
    out_path = os.path.join(directory, "out.tsv")
    h2 = "a\tb"
    write_tsv(left_path, [["b", "L"]], h2)
    write_tsv(right_path, [["a", "R"]], h2)
    proc = run(small, [
        "join-output-fail", left_path, right_path, out_path, "0", "0", "left", "0",
    ])
    text = proc.stdout + proc.stderr
    if "bad_alloc" not in text or "TEMPS 0" not in text or "LIVE before=0 after=0" not in text:
        raise AssertionError("pad fail\n" + text)
    write_tsv(left_path, [["a", "L"], ["b", "tail"]], h2)
    write_tsv(right_path, [["a", "R"]], h2)
    proc = run(small, [
        "join-output-fail", left_path, right_path, out_path, "0", "0", "left", "1",
    ])
    text = proc.stdout + proc.stderr
    if "bad_alloc" not in text or "TEMPS 0" not in text or "LIVE before=0 after=0" not in text:
        raise AssertionError("tail fail\n" + text)
    write_tsv(left_path, [["a", "L"]], h2)
    write_tsv(right_path, [["a", "R"]], h2)
    proc = run(small, [
        "join-output-fail", left_path, right_path, out_path, "0", "0", "inner", "0",
    ])
    text = proc.stdout + proc.stderr
    if "bad_alloc" not in text or "TEMPS 0" not in text or "LIVE before=0 after=0" not in text:
        raise AssertionError("pair fail\n" + text)
    payload = "p" * 80
    write_tsv(left_path, [["k", "L"], ["z", "miss"]], h2)
    write_tsv(right_path, [["k", payload] for _ in range(30)], h2)
    for mode in ("write", "read", "dir"):
        proc = run(small, [
            "join-io", left_path, right_path, out_path, "0", "0", mode, "full",
        ])
        text = proc.stdout + proc.stderr
        if proc.returncode == 0 or "TEMPS 0" not in text:
            raise AssertionError("%s\n%s" % (mode, text))
    proc = run(small, [
        "join-child-fail", left_path, right_path, out_path, "0", "0", "right", "init",
    ])
    text = proc.stdout + proc.stderr
    if "child init failed" not in text or "TEMPS 0" not in text or "LIVE before=0 after=0" not in text:
        raise AssertionError(text)
    proc = run(small, [
        "join-child-fail", left_path, right_path, out_path, "0", "0", "left", "next",
    ])
    text = proc.stdout + proc.stderr
    if "child next failed" not in text or "TEMPS 0" not in text or "LIVE before=0 after=0" not in text:
        raise AssertionError(text)
    print("EVIDENCE outer-cleanup pad tail pair io child")


def compact(row):
    cells = []
    for cell in row:
        if cell is None:
            cells.append("\\N")
        elif len(cell) > 16:
            cells.append("%s*%d" % (cell[0], len(cell)))
        else:
            cells.append(cell)
    return "\t".join(cells)


def long_table(count):
    rows = []
    for index in range(count):
        key = chr(ord("a") + index)
        paint = "x" if index % 2 == 0 else "y"
        rows.append([key, paint * 1400])
    return rows


def test_long_pad(page128):
    page800 = compile_driver(tempfile.mkdtemp(prefix="cs764-outer-page800-"), 4096, 800)
    header = "a\tb"
    for page_name, binary in (("128", page128), ("800", page800)):
        for mode in ("scan", "sort"):
            # Four 1400-byte rows do not fit a sort's minimum merge set at
            # 4096. Scan still runs that case; sort runs the two-row case.
            counts = (2, 4) if mode == "scan" else (2,)
            for count in counts:
                rows = long_table(count)
                for kind, left, right in (
                    ("left", rows, []),
                    ("right", [], rows),
                    ("full", rows, []),
                    ("full", [], rows),
                ):
                    info, got = expect_rows(
                        binary, left, right, [0], [0], header, header, kind, mode=mode)
                    if page_name == "128" and mode == "scan" and count == 2 and (
                            kind != "full" or left):
                        print("EVIDENCE long-unmatched %s page=128 mode=scan rows=%d peak=%s alloc_peak=%s budget=%s temps=%s live=%s" % (
                            kind, len(got), info["peak"], info["alloc_peak"],
                            info["budget"], info["temps"], info["live"]))
                        for row in got:
                            print(compact(row))
    directory = tempfile.mkdtemp(prefix="cs764-long-clean-")
    left_path = os.path.join(directory, "left.tsv")
    right_path = os.path.join(directory, "right.tsv")
    out_path = os.path.join(directory, "out.tsv")
    write_tsv(left_path, long_table(2), header)
    write_tsv(right_path, [], header)
    for skip in ("0", "1"):
        proc = run(page128, [
            "join-output-fail", left_path, right_path, out_path, "0", "0", "left", skip,
        ])
        text = proc.stdout + proc.stderr
        if "bad_alloc" not in text or "TEMPS 0" not in text or "LIVE before=0 after=0" not in text:
            raise AssertionError("long pad fail %s\n%s" % (skip, text))
    proc = run(page128, [
        "join-child-fail", left_path, right_path, out_path, "0", "0", "left", "next",
    ])
    text = proc.stdout + proc.stderr
    if "child next failed" not in text or "TEMPS 0" not in text or "LIVE before=0 after=0" not in text:
        raise AssertionError(text)
    print("EVIDENCE long-unmatched cleanup skip=0 skip=1 child-next live=0 temps=0")


def assert_swap_rejected(binary, left, right, kind):
    directory = tempfile.mkdtemp(prefix="cs764-swap-")
    left_path = os.path.join(directory, "left.tsv")
    right_path = os.path.join(directory, "right.tsv")
    out_path = os.path.join(directory, "out.tsv")
    write_tsv(left_path, left, "a\tb")
    write_tsv(right_path, right, "a\tb")
    proc = run(binary, [
        "join-fault", left_path, right_path, out_path, "0", "0", "swap", kind,
    ])
    text = proc.stdout + proc.stderr
    got = read_rows(out_path) if os.path.exists(out_path) else []
    if proc.returncode == 0 or "witness: join contents changed" not in text:
        raise AssertionError("%s did not reject\n%s" % (kind, text))
    if "verified=1" in text or "TEMPS 0" not in text or "LIVE before=0 after=0" not in text:
        raise AssertionError(text)
    return got


def test_side_tag(binary):
    header = "a\tb"
    for kind in ("inner", "left", "right", "full"):
        info, got = expect_rows(
            binary, [["k", "LEFT"]], [["k", "RIGHT"]], [0], [0], header, header, kind)
        if got != [["k", "LEFT", "k", "RIGHT"]]:
            raise AssertionError("%s %s" % (kind, got))
        if int(info["peak"]) > int(info["budget"]) or info["verified"] != "1":
            raise AssertionError(info)
    print("EVIDENCE swap-honest k LEFT k RIGHT verified=1 peak checked")
    for kind in ("inner", "left", "right", "full"):
        got = assert_swap_rejected(
            binary, [["k", "LEFT"]], [["k", "RIGHT"]], kind)
        if got != [["k", "RIGHT", "k", "LEFT"]]:
            raise AssertionError("%s swapped output %s" % (kind, got))
        print("EVIDENCE swap-matched %s output=k RIGHT k LEFT rejected witness contents verified=false" % kind)
    pads = (
        ("left", [["a", "LEFT"]], [], [None, None, "a", "LEFT"]),
        ("right", [], [["b", "RIGHT"]], ["b", "RIGHT", None, None]),
        ("full", [["a", "LEFT"]], [], [None, None, "a", "LEFT"]),
        ("full", [], [["b", "RIGHT"]], ["b", "RIGHT", None, None]),
    )
    for kind, left, right, swapped in pads:
        got = assert_swap_rejected(binary, left, right, kind)
        if got != [swapped]:
            raise AssertionError("%s pad swap %s" % (kind, got))
        print("EVIDENCE swap-unmatched %s output=%s rejected witness contents verified=false" % (
            kind, compact(swapped)))


def main():
    work = tempfile.mkdtemp(prefix="cs764-outer-build-")
    default_binary = compile_driver(os.path.join(work, "default"))
    small_binary = compile_driver(os.path.join(work, "small"), 4096, 128)
    case("shapes", lambda: test_shapes(default_binary))
    case("reject", lambda: test_reject(default_binary))
    case("faults", lambda: test_faults(default_binary))
    case("budget", lambda: test_budget(small_binary))
    case("cleanup", lambda: test_cleanup(small_binary))
    case("long-pad", lambda: test_long_pad(small_binary))
    case("side-tag", lambda: test_side_tag(small_binary))
    print("outer-join tests passed=%d failed=%d" % (PASSED, FAILED))
    return 0 if FAILED == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
