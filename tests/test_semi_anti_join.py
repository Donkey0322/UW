#!/usr/bin/env python3
"""SEMI and ANTI merge joins against an existence oracle.

Each preserved row is kept or dropped on its own. The other side's
duplicates do not multiply the output. NULL keys do not match.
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
KINDS = ("left-semi", "right-semi", "left-anti", "right-anti")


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


def row_matches(left, right, left_keys, right_keys):
    if null_key(left, left_keys) or null_key(right, right_keys):
        return False
    return cell_key(left, left_keys) == cell_key(right, right_keys)


def oracle(left, right, left_keys, right_keys, kind):
    """Existence, one decision per preserved input row. Not a merge copy."""
    out = []
    if kind in ("left-semi", "left-anti"):
        want = kind == "left-semi"
        for row in left:
            hit = any(row_matches(row, other, left_keys, right_keys) for other in right)
            if hit == want:
                out.append(list(row))
        return out
    want = kind == "right-semi"
    for row in right:
        hit = any(row_matches(other, row, left_keys, right_keys) for other in left)
        if hit == want:
            out.append(list(row))
    return out


def execute(binary, left, right, left_keys, right_keys, header_l, header_r,
            kind, mode="scan", limit="all", command="join-tsv-alloc", opaque="none"):
    directory = tempfile.mkdtemp(prefix="cs764-exist-")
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
                kind, mode="scan", limit="all", command="join-tsv-alloc", opaque="none"):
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
    expected = oracle(oracle_left, oracle_right, left_keys, right_keys, kind)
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


def test_shapes(binary):
    h2 = "a\tb"
    h3 = "a\tb\tc"
    left = [["k", "a"], ["k", "a"], ["z", "b"]]
    right = [["k", "x"], ["k", "y"]]
    expect = {
        "left-semi": [["k", "a"], ["k", "a"]],
        "right-semi": [["k", "x"], ["k", "y"]],
        "left-anti": [["z", "b"]],
        "right-anti": [],
    }
    for kind in KINDS:
        info, got = expect_rows(binary, left, right, [0], [0], h2, h2, kind)
        if got != expect[kind]:
            raise AssertionError("%s %s" % (kind, got))
        print("EVIDENCE %s rows=%s" % (kind, got))
    for kind in KINDS:
        expect_rows(binary, [], [], [0], [0], h2, h2, kind)
        expect_rows(binary, [], [["a", "R"]], [0], [0], h2, h2, kind)
        expect_rows(binary, [["a", "L"]], [], [0], [0], h2, h2, kind)
        expect_rows(binary, [["a", "L"]], [["a", "R"]], [0], [0], h2, h2, kind)
        expect_rows(binary, [["a", "L"]], [["b", "R"]], [0], [0], h2, h2, kind)
        expect_rows(
            binary,
            [["k", "a"], ["m", "b"], ["m", "c"], ["z", "d"]],
            [["m", "x"]],
            [0], [0], h2, h2, kind)
        expect_rows(
            binary,
            [["k", "only"]],
            [["a", "r"], ["k", "x"], ["k", "y"], ["z", "t"]],
            [0], [0], h2, h2, kind)
    null_left = [[None, "L1"], [None, "L2"], ["k", "keep"], ["k", None]]
    null_right = [[None, "R1"], [None, "R2"], ["k", "x"]]
    for kind in KINDS:
        got_info = expect_rows(binary, null_left, null_right, [0], [0], h2, h2, kind)[1]
        if kind == "left-semi" and [None, "L1"] in got_info:
            raise AssertionError(got_info)
        if kind == "left-anti":
            if [None, "L1"] not in got_info or [None, "L2"] not in got_info:
                raise AssertionError(got_info)
            if ["k", "keep"] in got_info:
                raise AssertionError(got_info)
        if kind == "right-anti" and [None, "R1"] not in got_info:
            raise AssertionError(got_info)
    print("EVIDENCE null-key semi excludes and anti keeps")
    expect_rows(
        binary,
        [["k", None, "p"], ["k", "a", "q"]],
        [["k", "a", "r"]],
        [0, 1], [0, 1], h3, h3, "left-semi")
    expect_rows(
        binary,
        [["k", None, "p"]],
        [["k", "a", "r"]],
        [0, 1], [0, 1], h3, h3, "left-anti")
    expect_rows(
        binary,
        [["b", "1", "L"]],
        [["1", "b", "R"], ["1", "c", "S"]],
        [1, 0], [0, 1], h3, h3, "right-semi")
    expect_rows(
        binary,
        [["01", "L"]],
        [["1", "R"]],
        [0], [0], h2, h2, "left-anti")
    expect_rows(
        binary,
        [["k", "L", "extra"]],
        [["k", "R"]],
        [0], [0], h3, h2, "left-semi")
    expect_rows(
        binary,
        [["k", "L"]],
        [["k", "R", "wide"]],
        [0], [0], h2, h3, "right-anti")


def test_reject(binary):
    directory = tempfile.mkdtemp(prefix="cs764-exist-bad-")
    path = os.path.join(directory, "t.tsv")
    out = os.path.join(directory, "out.tsv")
    write_tsv(path, [], "a\tb")
    for kind in KINDS:
        for keys in (("5", "5"), ("", "0"), ("0,1", "0")):
            proc = run(binary, [
                "join-tsv", path, path, out, keys[0], keys[1], "scan", "all", "none", kind,
            ])
            text = proc.stdout + proc.stderr
            if proc.returncode == 0 or "TEMPS 0" not in text:
                raise AssertionError(text)
            if "invalid join key" not in text and "join requires a key" not in text \
                    and "join key counts differ" not in text and "missing keys" not in text:
                raise AssertionError(text)
    write_tsv(path, [["b", "1"], ["a", "2"]], "a\tb")
    good = os.path.join(directory, "good.tsv")
    write_tsv(good, [["a", "R"], ["c", "tail"]], "a\tb")
    for kind, bad_side in (("left-semi", "left"), ("right-anti", "right")):
        left_path = path if bad_side == "left" else good
        right_path = path if bad_side == "right" else good
        proc = run(binary, [
            "join-tsv", left_path, right_path, out, "0", "0", "scan", "all", "none", kind,
        ])
        text = proc.stdout + proc.stderr
        if proc.returncode == 0 or "join input is not sorted" not in text:
            raise AssertionError("%s\n%s" % (kind, text))
        if "TEMPS 0" not in text or "LIVE before=0 after=0" not in text:
            raise AssertionError(text)


def test_big_group(binary):
    h2 = "a\tb"
    left = [["k", "a"], ["k", "b"], ["k", "c"]]
    small_right = [["k", "r0"], ["k", "r1"]]
    big_right = [["k", "r%04d" % i] for i in range(2000)]
    info_small, _ = expect_rows(binary, left, small_right, [0], [0], h2, h2, "left-semi")
    info_big, got = expect_rows(binary, left, big_right, [0], [0], h2, h2, "left-semi")
    if len(got) != 3 or info_big["spills"] != "0":
        raise AssertionError(info_big)
    if info_big["left_in"] != "3" or info_big["right_in"] != "2000":
        raise AssertionError(info_big)
    if int(info_big["held_peak"]) > 16:
        raise AssertionError(info_big)
    if int(info_big["peak"]) > int(info_small["peak"]) + 1024:
        raise AssertionError("peak grew with the group %s %s" % (info_small, info_big))
    if info_big["alloc_tracked"] == "1" and int(info_big["alloc_peak"]) > int(info_small["alloc_peak"]) + 1024:
        raise AssertionError(info_big)
    early, early_rows = expect_rows(
        binary, left, big_right, [0], [0], h2, h2, "left-semi", limit="1")
    if early["rows"] != "1" or early["right_in"] != "1" or early["left_in"] != "1":
        raise AssertionError(early)
    if early_rows != [["k", "a"]]:
        raise AssertionError(early_rows)
    huge_left = [["k", "L%04d" % i] for i in range(2000)]
    few_right = [["k", "x"], ["k", "y"]]
    info_right, got_right = expect_rows(
        binary, huge_left, few_right, [0], [0], h2, h2, "right-semi")
    if len(got_right) != 2 or info_right["spills"] != "0" or info_right["left_in"] != "2000":
        raise AssertionError(info_right)
    early_right, _ = expect_rows(
        binary, huge_left, few_right, [0], [0], h2, h2, "right-semi", limit="1")
    if early_right["left_in"] != "1" or early_right["right_in"] != "1" or early_right["rows"] != "1":
        raise AssertionError(early_right)
    print("EVIDENCE big-group left-semi in=%s/%s out=%s held_peak=%s peak=%s alloc_peak=%s spills=%s early_right_in=%s" % (
        info_big["left_in"], info_big["right_in"], info_big["rows"], info_big["held_peak"],
        info_big["peak"], info_big["alloc_peak"], info_big["spills"], early["right_in"]))
    print("EVIDENCE big-group right-semi in=%s/%s out=%s spills=%s early_left_in=%s" % (
        info_right["left_in"], info_right["right_in"], info_right["rows"],
        info_right["spills"], early_right["left_in"]))


def test_budget(small):
    h2 = "a\tb"
    long_text = "x" * 1400
    for kind in KINDS:
        if kind.startswith("left"):
            left = [["a", long_text], ["b", "y" * 1400]]
            right = [["a", "r"]] if "semi" in kind else [["z", "r"]]
        else:
            left = [["a", "l"]] if "semi" in kind else [["z", "l"]]
            right = [["a", long_text], ["b", "y" * 1400]]
        info, got = expect_rows(small, left, right, [0], [0], h2, h2, kind)
        if int(info["peak"]) > 4096:
            raise AssertionError(info)
    left = [["k%02d" % i, "L"] for i in range(40, 0, -1)]
    right = [["k%02d" % i, "R"] for i in range(20, 60)]
    info, _ = expect_rows(small, left, right, [0], [0], h2, h2, "left-semi", mode="sort")
    if int(info["left_runs"]) < 1 or int(info["right_runs"]) < 1:
        raise AssertionError(info)
    print("EVIDENCE semi-sort left_runs=%s right_runs=%s peak=%s spills=%s" % (
        info["left_runs"], info["right_runs"], info["peak"], info["spills"]))
    for opaque in ("left", "right", "both", "need-left", "need-both", "stuck-right", "stuck-both"):
        info, got = expect_rows(
            small,
            [["k", "a"], ["m", "b"]],
            [["k", "x"], ["k", "y"], ["z", "t"]],
            [0], [0], h2, h2, "left-semi", opaque=opaque)
        if len(got) != 1:
            raise AssertionError("%s %s" % (opaque, got))


def test_faults(binary):
    h2 = "a\tb"
    faults = (
        ("amplify", "left-semi", [["k", "a"], ["k", "b"]], [["k", "x"], ["k", "y"]]),
        ("once", "left-semi", [["k", "a"], ["k", "a"]], [["k", "x"]]),
        ("invert", "left-semi", [["k", "a"], ["z", "b"]], [["k", "x"]]),
        ("invert", "left-anti", [["k", "a"], ["z", "b"]], [["k", "x"]]),
        ("drop", "right-semi", [["k", "a"]], [["k", "x"], ["k", "y"]]),
        ("dup", "left-anti", [["z", "b"]], [["k", "x"]]),
        ("mutate", "left-semi", [["k", "a"]], [["k", "x"]]),
        ("wrongside", "left-semi", [["k", "LEFT"]], [["k", "RIGHT"]]),
        ("wrongside", "right-anti", [["m", "LEFT"]], [["k", "RIGHT"]]),
        ("first", "left-semi", [["k", "1", "a"], ["k", "2", "b"]], [["k", "9", "x"]], "a\tb\tc", "a\tb\tc", "0,1", "0,1"),
        ("null", "left-semi", [[None, "L"]], [[None, "R"]]),
        ("preskip", "left-semi", [["k", "a"], ["k", "b"], ["z", "c"]], [["k", "x"]]),
        ("skip", "right-semi", [["a", "L"], ["k", "L"]], [["k", "x"], ["k", "y"]]),
        ("droptail", "left-anti", [["a", "L"], ["z", "tail"]], [["a", "R"]]),
    )
    for item in faults:
        name, kind, left, right = item[0], item[1], item[2], item[3]
        header_l = item[4] if len(item) > 4 else h2
        header_r = item[5] if len(item) > 5 else h2
        keys_l = item[6] if len(item) > 6 else "0"
        keys_r = item[7] if len(item) > 7 else "0"
        directory = tempfile.mkdtemp(prefix="cs764-exist-fault-")
        left_path = os.path.join(directory, "left.tsv")
        right_path = os.path.join(directory, "right.tsv")
        out_path = os.path.join(directory, "out.tsv")
        write_tsv(left_path, left, header_l)
        write_tsv(right_path, right, header_r)
        proc = run(binary, [
            "join-fault", left_path, right_path, out_path, keys_l, keys_r, name, kind,
        ])
        text = proc.stdout + proc.stderr
        if proc.returncode == 0 or "witness: join" not in text:
            raise AssertionError("%s %s did not fail\n%s" % (name, kind, text))
        if "verified=1" in text or "TEMPS 0" not in text:
            raise AssertionError(text)
    print("EVIDENCE semi-faults amplify once invert drop dup mutate wrongside first null preskip skip droptail")


def test_downstream(binary):
    directory = tempfile.mkdtemp(prefix="cs764-exist-down-")
    left_path = os.path.join(directory, "left.tsv")
    right_path = os.path.join(directory, "right.tsv")
    out_path = os.path.join(directory, "out.tsv")
    empty = os.path.join(directory, "empty.tsv")
    write_tsv(left_path, [["a", "a"], ["a", "a"], ["m", "b"]], "a\tb")
    write_tsv(right_path, [["a", "x"]], "a\tb")
    write_tsv(empty, [], "a\tb")
    proc = run(binary, [
        "join-downstream", left_path, right_path, out_path, "0", "0", "left-semi", "sort", "0",
    ])
    text = proc.stdout + proc.stderr
    if proc.returncode != 0:
        raise AssertionError(text)
    got = read_rows(out_path)
    if got != [["a", "a"], ["a", "a"]]:
        raise AssertionError(got)
    if "verified=1" not in text:
        raise AssertionError(text)
    proc = run(binary, [
        "join-downstream", left_path, right_path, out_path, "0", "0", "left-semi", "count", "0",
    ])
    text = proc.stdout + proc.stderr
    if proc.returncode != 0:
        raise AssertionError(text)
    got = read_rows(out_path)
    if got != [["a", "2"]]:
        raise AssertionError(got)
    proc = run(binary, [
        "join-downstream", empty, empty, out_path, "0", "0", "left-semi", "sort", "5",
    ])
    text = proc.stdout + proc.stderr
    if proc.returncode == 0 or "invalid sort key" not in text:
        raise AssertionError(text)
    if "TEMPS 0" not in text or "LIVE before=0 after=0" not in text:
        raise AssertionError(text)
    wide = os.path.join(directory, "wide.tsv")
    write_tsv(wide, [], "a\tb\tc")
    proc = run(binary, [
        "join-downstream", empty, wide, out_path, "0", "0", "right-semi", "sort", "2",
    ])
    text = proc.stdout + proc.stderr
    if proc.returncode != 0 or "verified=1" not in text:
        raise AssertionError(text)
    proc = run(binary, [
        "join-downstream", empty, wide, out_path, "0", "0", "right-semi", "count", "3",
    ])
    text = proc.stdout + proc.stderr
    if proc.returncode == 0 or "invalid sort key" not in text or "LIVE before=0 after=0" not in text:
        raise AssertionError(text)
    print("EVIDENCE downstream sort count and empty-schema key rejection")


def child_rows(kind):
    # SEMI must already have a match. ANTI must already have an unmatched
    # preserved row, so the failure after the first output is real.
    if kind == "left-semi" or kind == "right-semi":
        return [["k", "a1"], ["k", "a2"]], [["k", "x1"], ["k", "x2"]]
    if kind == "left-anti":
        return [["a", "L1"], ["z", "L2"]], [["m", "R1"], ["q", "R2"]]
    return [["m", "L1"], ["z", "L2"]], [["a", "R1"], ["b", "R2"]]


def line_fields(text, prefix):
    for line in text.splitlines():
        if line.startswith(prefix):
            return fields(line)
    return None


def output_line_count(path):
    if not os.path.exists(path):
        return 0
    with open(path, "r", encoding="ascii") as handle:
        body = handle.read()
    if body == "":
        return 0
    return len(body.splitlines())


def assert_child_failure(text, out_path, kind, side, point):
    child = line_fields(text, "CHILD ")
    summary = line_fields(text, "SUMMARY ")
    verified = line_fields(text, "VERIFIED ")
    iters = line_fields(text, "ITERS ")
    if child is None or summary is None or verified is None or iters is None:
        raise AssertionError(text)
    if child["kind"] != kind or child["side"] != side or child["point"] != point:
        raise AssertionError(text)
    rows = int(child["rows"])
    if point == "init":
        if rows != 0 or "child init failed" not in text or summary["present"] != "0":
            raise AssertionError(text)
        if "RECOVER " in text:
            raise AssertionError(text)
    elif point == "next":
        if rows != 0 or output_line_count(out_path) != 0 or "child next failed" not in text:
            raise AssertionError(text)
    else:
        if rows < 1 or "child next failed" not in text:
            raise AssertionError(text)
        if output_line_count(out_path) != rows:
            raise AssertionError("output file rows != %d\n%s" % (rows, text))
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
    if (iters["join_before"] != "0" or iters["join_after"] != "0"
            or iters["sort_before"] != "0" or iters["sort_after"] != "0"):
        raise AssertionError(text)
    print("EVIDENCE child kind=%s side=%s point=%s rows=%d summary=%s verified=0 recover=%s"
          % (kind, side, point, rows,
             "absent" if summary["present"] == "0"
             else "failed=%s complete=%s" % (summary["failed"], summary["complete"]),
             "n/a" if point == "init" else "threw"))


def test_cleanup(small):
    directory = tempfile.mkdtemp(prefix="cs764-exist-clean-")
    left_path = os.path.join(directory, "left.tsv")
    right_path = os.path.join(directory, "right.tsv")
    out_path = os.path.join(directory, "out.tsv")
    h2 = "a\tb"
    write_tsv(left_path, [["a", "L"]], h2)
    write_tsv(right_path, [["a", "R"]], h2)
    proc = run(small, [
        "join-output-fail", left_path, right_path, out_path, "0", "0", "left-semi", "0",
    ])
    text = proc.stdout + proc.stderr
    if "bad_alloc" not in text or "TEMPS 0" not in text or "LIVE before=0 after=0" not in text:
        raise AssertionError(text)
    for kind in KINDS:
        left_rows, right_rows = child_rows(kind)
        for side in ("left", "right"):
            for point in ("init", "next", "next-after"):
                write_tsv(left_path, left_rows, h2)
                write_tsv(right_path, right_rows, h2)
                if os.path.exists(out_path):
                    os.remove(out_path)
                proc = run(small, [
                    "join-child-fail", left_path, right_path, out_path,
                    "0", "0", side, point, kind,
                ])
                text = proc.stdout + proc.stderr
                if proc.returncode == 0:
                    raise AssertionError(text)
                assert_child_failure(text, out_path, kind, side, point)


def main():
    work = tempfile.mkdtemp(prefix="cs764-exist-build-")
    default_binary = compile_driver(os.path.join(work, "default"))
    small_binary = compile_driver(os.path.join(work, "small"), 4096, 128)
    case("shapes", lambda: test_shapes(default_binary))
    case("reject", lambda: test_reject(default_binary))
    case("big-group", lambda: test_big_group(default_binary))
    case("faults", lambda: test_faults(default_binary))
    case("downstream", lambda: test_downstream(default_binary))
    case("budget", lambda: test_budget(small_binary))
    case("cleanup", lambda: test_cleanup(small_binary))
    print("semi-anti tests passed=%d failed=%d" % (PASSED, FAILED))
    return 0 if FAILED == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
