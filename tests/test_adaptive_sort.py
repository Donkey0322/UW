#!/usr/bin/env python3
"""Adaptive batch merge sort.

The oracle is a full-row Python sort. Comparison counts decide the benefit
checks. Wall-clock time does not. N-1 is required only for one monotonic
batch that fits in memory, not for a whole external sort.
"""

import math
import os
import random
import re
import shutil
import subprocess
import sys
import tempfile

SRC = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
FLAGS = ""
TEST = os.path.join(SRC, "Test.exe")
for arg in sys.argv[1:]:
    if arg.startswith("--flags="):
        FLAGS = arg.split("=", 1)[1]
    elif arg.startswith("--test="):
        TEST = arg.split("=", 1)[1]

SANITIZER = "sanitize" in FLAGS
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
    "RunStore.cpp",
    "InStream.cpp",
    "Aggregate.cpp",
    "MergeJoin.cpp", "HashJoin.cpp",
    "Filter.cpp",
]

ADAPTIVE_RE = re.compile(
    r"sort-stats-adaptive enabled=(\d+) detect_comparisons=(\d+) "
    r"boundary_comparisons=(\d+) batch_ascending=(\d+) "
    r"batch_strict_descending=(\d+) skipped_merges=(\d+)"
)
STAT_RE = re.compile(
    r"sort-stats input=(\d+) output=(\d+) produced=(\d+) comparisons=(\d+)"
)
SPLIT_RE = re.compile(
    r"sort-stats-external-comparisons run_generation=(\d+) merge=(\d+)"
)

PASSED = 0
FAILED = 0
ALLOC_NOTE = False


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
    lines = []
    with open(os.path.join(SRC, "MemHierarchy.h"), "r", encoding="ascii") as handle:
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


def run(binary, args, timeout=120):
    return subprocess.run(
        [binary] + args,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        universal_newlines=True,
        timeout=timeout,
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


def prefix_line(stdout):
    for line in stdout.splitlines():
        if line.startswith("PREFIX "):
            return fields(line)
    raise AssertionError("missing PREFIX\n%s" % stdout)


def adaptive_stats(stderr):
    matches = ADAPTIVE_RE.findall(stderr)
    if len(matches) != 1:
        raise AssertionError("expected one sort-stats-adaptive line, got %d\n%s" % (len(matches), stderr))
    enabled, detect, boundary, ascending, descending, skipped = matches[0]
    return {
        "enabled": int(enabled),
        "detect": int(detect),
        "boundary": int(boundary),
        "batch_ascending": int(ascending),
        "batch_strict_descending": int(descending),
        "skipped_merges": int(skipped),
    }


def comparison_stats(stderr):
    stats = STAT_RE.findall(stderr)
    splits = SPLIT_RE.findall(stderr)
    if len(stats) != 1 or len(splits) != 1:
        raise AssertionError("missing comparison stats\n%s" % stderr)
    comparisons = int(stats[0][3])
    run_gen = int(splits[0][0])
    merge = int(splits[0][1])
    if comparisons != run_gen + merge:
        raise AssertionError("comparisons %d != run %d + merge %d" % (comparisons, run_gen, merge))
    return comparisons, run_gen, merge


def note_alloc(info):
    global ALLOC_NOTE
    if info.get("alloc_tracked") == "1":
        peak = int(info["alloc_peak"])
        budget = int(info["budget"])
        if peak > budget:
            raise AssertionError("measured allocations %d exceed budget %d" % (peak, budget))
        return
    if SANITIZER:
        ALLOC_NOTE = True
        print("  NOT-RUN alloc-tracking; not counted as passed")
        return
    raise AssertionError("allocation tracking did not run")


def require_budget(info):
    if int(info["peak"]) > int(info["budget"]):
        raise AssertionError("peak %s exceeds budget %s" % (info["peak"], info["budget"]))
    if int(info["temps"]) != 0:
        raise AssertionError("temporary directories left: %s" % info)
    note_alloc(info)


def write_fixed(path, records):
    with open(path, "w", encoding="ascii", newline="\n") as handle:
        for record in records:
            handle.write(record + "\n")


def read_fixed(path):
    with open(path, "r", encoding="ascii") as handle:
        lines = handle.read().split("\n")
    if lines and lines[-1] == "":
        lines.pop()
    return lines


def write_tsv(path, rows, header):
    with open(path, "w", encoding="ascii", newline="\n") as handle:
        handle.write(header + "\n")
        for row in rows:
            handle.write("\t".join("\\N" if cell is None else cell for cell in row) + "\n")


def read_tsv(path):
    with open(path, "r", encoding="ascii") as handle:
        text = handle.read().split("\n")
    if text and text[-1] == "":
        text.pop()
    rows = []
    for line in text:
        rows.append(tuple(None if cell == "\\N" else cell for cell in line.split("\t")))
    return rows


def order_key(row, keys):
    def one(value):
        if value is None:
            return (0, "")
        return (1, value)
    return tuple(one(row[key]) for key in keys)


def fixed_key(index, size):
    chars = []
    value = index
    for _ in range(size):
        chars.append(chr(ord("a") + (value % 26)))
        value //= 26
    return "".join(reversed(chars))


def sort_cli(records, size, adaptive, count=None):
    work = tempfile.mkdtemp(prefix="cs764-adapt-")
    try:
        source = os.path.join(work, "in.txt")
        output = os.path.join(work, "out.txt")
        write_fixed(source, records)
        args = [
            "--input", source,
            "--output", output,
            "--size", str(size),
            "--count", str(len(records) if count is None else count),
            "--adaptive", adaptive,
        ]
        proc = run(TEST, args)
        if proc.returncode != 0:
            raise AssertionError(proc.stderr)
        got = read_fixed(output)
        comparisons, _run_gen, _merge = comparison_stats(proc.stderr)
        return got, comparisons, adaptive_stats(proc.stderr)
    finally:
        shutil.rmtree(work, ignore_errors=True)


def expect_fixed(records, size, adaptive, count=None):
    got, comparisons, stats = sort_cli(records, size, adaptive, count)
    expected = sorted(records if count is None else records[:count])
    if got != expected:
        raise AssertionError("mismatch\n%s\n%s" % (got, expected))
    return comparisons, stats


def sort_tsv_cli(rows, keys, adaptive, header="k\tp"):
    work = tempfile.mkdtemp(prefix="cs764-adapt-")
    try:
        source = os.path.join(work, "in.tsv")
        output = os.path.join(work, "out.tsv")
        write_tsv(source, rows, header)
        proc = run(TEST, [
            "--tsv", "--input", source, "--output", output,
            "--keys", ",".join(str(key) for key in keys),
            "--adaptive", adaptive,
        ])
        if proc.returncode != 0:
            raise AssertionError(proc.stderr)
        got = read_tsv(output)
        comparisons, _run_gen, _merge = comparison_stats(proc.stderr)
        return got, comparisons, adaptive_stats(proc.stderr)
    finally:
        shutil.rmtree(work, ignore_errors=True)


def run_driver(binary, args):
    proc = run(binary, args)
    if proc.returncode != 0:
        raise AssertionError(proc.stdout + proc.stderr)
    return proc


def main():
    if not os.path.isfile(TEST):
        print("FAIL missing Test.exe %s" % TEST)
        sys.exit(1)
    build = tempfile.mkdtemp(prefix="cs764-adapt-build-")
    try:
        default = compile_driver(os.path.join(build, "default"))
        page128 = compile_driver(os.path.join(build, "p128"), 4096, 128)
        page800 = compile_driver(os.path.join(build, "p800"), 4096, 800)

        def test_cli_switch():
            proc = run(TEST, ["--help"])
            if proc.returncode != 0 or "--adaptive" not in proc.stdout:
                raise AssertionError("help does not mention --adaptive")
            missing = run(TEST, ["--adaptive"])
            if missing.returncode == 0 or "error:" not in missing.stderr:
                raise AssertionError(missing.stderr)
            bad = run(TEST, ["--adaptive", "maybe", "--count", "1", "--size", "1"])
            if bad.returncode == 0 or "on or off" not in bad.stderr:
                raise AssertionError(bad.stderr)
            bare = run(TEST, ["--count", "2", "--size", "1", "--output", os.path.join(build, "bare.txt")])
            if bare.returncode != 0:
                raise AssertionError(bare.stderr)
            if adaptive_stats(bare.stderr)["enabled"] != 1:
                raise AssertionError("omitting --adaptive did not default to on")
            comparisons, stats = expect_fixed(["a", "b", "c", "d"], 1, "on")
            if comparisons != 3 or stats["batch_ascending"] != 1 or stats["detect"] != 3:
                raise AssertionError((comparisons, stats))
            off, off_stats = expect_fixed(["a", "b", "c", "d"], 1, "off")
            if off != 4 or off_stats["enabled"] != 0 or off_stats["detect"] != 0:
                raise AssertionError((off, off_stats))

        def test_shapes():
            samples = [
                ("empty", [], 1),
                ("single", ["q"], 1),
                ("pair", ["b", "a"], 1),
                ("odd", [fixed_key(i, 1) for i in (3, 1, 4, 1, 5)], 1),
                ("six", [fixed_key(i, 2) for i in (5, 0, 2, 2, 9, 1)], 2),
                ("nine", [fixed_key((i * 3) % 9, 2) for i in range(9)], 2),
                ("ascending", [fixed_key(i, 4) for i in range(10)], 4),
                ("strict", [fixed_key(i, 4) for i in range(9, -1, -1)], 4),
                ("equal", ["zzzz"] * 7, 4),
                ("swaps", [fixed_key(i ^ 1, 3) for i in range(12)], 3),
                ("blocks", blocks(20, 5, 3), 4),
                ("random", shuffled(24, 42, 4), 4),
            ]
            for name, records, size in samples:
                for adaptive in ("on", "off"):
                    expect_fixed(records, size, adaptive)

        def test_tsv_stability():
            rows = [
                ("b", "first"),
                ("b", "second"),
                ("a", "third"),
                ("c", "only"),
                ("b", "third-b"),
            ]
            # Descending keys with equals. A full reverse would swap the b rows.
            descending = [("c", "1"), ("b", "earlier"), ("b", "later"), ("a", "0")]
            nulls = [("m", None), (None, "n"), ("m", "a"), (None, None), ("a", "z")]
            compound = [("b", "a"), ("a", "c"), ("a", "b"), ("b", "a"), (None, "0")]
            same = [("k", "p0"), ("k", "p1"), ("k", "p2")]
            for adaptive in ("on", "off"):
                for keys, table in (
                    ([0], rows),
                    ([0], descending),
                    ([0], nulls),
                    ([1, 0], compound),
                    ([0], same),
                ):
                    got, _comparisons, _stats = sort_tsv_cli(table, keys, adaptive)
                    expect = sorted(table, key=lambda row: order_key(row, keys))
                    if got != expect:
                        raise AssertionError("%s %s\n%s\n%s" % (adaptive, keys, got, expect))
                got, comparisons, stats = sort_tsv_cli(same, [0], adaptive)
                if got != same:
                    raise AssertionError(got)
                if adaptive == "on" and (comparisons != 2 or stats["batch_ascending"] != 1):
                    raise AssertionError((comparisons, stats))

        def test_distinct_and_count():
            rows = [("b", "1"), ("a", "1"), ("b", "1"), ("a", "2"), ("a", "1")]
            for adaptive in ("on", "off"):
                token = "adaptive=" + adaptive
                write_tsv(os.path.join(build, "d-in.tsv"), rows, "k\tp")
                witness = run_driver(default, [
                    "sort-distinct", os.path.join(build, "d-in.tsv"),
                    os.path.join(build, "d-out.tsv"), "0,1", token,
                ])
                info = fields(result_line(witness.stdout))
                if info.get("verified") != "1":
                    raise AssertionError(info)
                got = read_tsv(os.path.join(build, "d-out.tsv"))
                expect = sorted(set(rows), key=lambda row: order_key(row, [0, 1]))
                if got != expect:
                    raise AssertionError(got)
                counted = run_driver(default, [
                    "sort-count-alloc", os.path.join(build, "d-in.tsv"),
                    os.path.join(build, "c-out.tsv"), "0", "*", token,
                ])
                info = fields(result_line(counted.stdout))
                require_budget(info)
                groups = {}
                for row in rows:
                    groups[row[0]] = groups.get(row[0], 0) + 1
                expect_count = [(key, str(groups[key])) for key in sorted(groups)]
                if read_tsv(os.path.join(build, "c-out.tsv")) != expect_count:
                    raise AssertionError(read_tsv(os.path.join(build, "c-out.tsv")))

        def test_prefix():
            for kind, count, flag in (
                ("ascending", 7, "batch_ascending"),
                ("strict-descending", 7, "batch_strict_descending"),
                ("equal", 7, "batch_ascending"),
            ):
                proc = run_driver(default, ["prefix-sort", kind, "8", "3", "on"])
                info = prefix_line(proc.stdout)
                if info["order"] != "1" or info["suffix"] != "1" or info["identity"] != "1":
                    raise AssertionError(info)
                if info["comparisons"] != str(count) or info["detect"] != str(count):
                    raise AssertionError(info)
                if info[flag] != "1" or info["peak"] != "0":
                    raise AssertionError(info)
                off = prefix_line(run_driver(default, ["prefix-sort", kind, "8", "3", "off"]).stdout)
                if off["order"] != "1" or off["suffix"] != "1" or off["permutation"] != "1":
                    raise AssertionError(off)
                if int(off["comparisons"]) <= count:
                    raise AssertionError(off)
            mixed = prefix_line(run_driver(default, ["prefix-sort", "mixed", "8", "4", "on"]).stdout)
            if mixed["order"] != "1" or mixed["suffix"] != "1" or mixed["identity"] != "0":
                raise AssertionError(mixed)
            if mixed["batch_ascending"] != "0" or mixed["batch_strict_descending"] != "0":
                raise AssertionError(mixed)
            if int(mixed["peak"]) <= 0:
                raise AssertionError(mixed)
            for kind in ("ascending", "strict-descending", "mixed"):
                tiny = prefix_line(run_driver(default, ["prefix-sort", kind, "0", "3", "on"]).stdout)
                one = prefix_line(run_driver(default, ["prefix-sort", kind, "1", "2", "on"]).stdout)
                if tiny["comparisons"] != "0" or one["comparisons"] != "0":
                    raise AssertionError((tiny, one))
                if tiny["suffix"] != "1" or one["suffix"] != "1":
                    raise AssertionError((tiny, one))

        def test_isolation():
            proc = run_driver(default, ["adaptive-isolation"])
            if "ISOLATION ok=1" not in proc.stdout:
                raise AssertionError(proc.stdout)

        def test_external():
            check_external(default, 12, 8, 0, "memory")
            check_external(page128, 80, 8, 1, "one-round")
            check_external(page800, 200, 8, 2, "multi-round")

        def test_cleanup():
            folder = tempfile.mkdtemp(prefix="cs764-adapt-clean-")
            try:
                write_fixed(os.path.join(folder, "in.txt"), ["%08d" % (i % 9) for i in range(80)])
                early = run(page128, ["early", os.path.join(folder, "in.txt"), "80", "8"])
                if early.returncode != 0 or "temps=0" not in early.stdout:
                    raise AssertionError(early.stdout + early.stderr)
                bad = run(page128, ["write-fail", os.path.join(folder, "in.txt"), "80", "8"])
                if bad.returncode == 0 or "TEMPS 0" not in bad.stdout:
                    raise AssertionError(bad.stdout + bad.stderr)
                huge = run(page128, ["oversize", "5000"])
                if huge.returncode == 0 or "TEMPS 0" not in huge.stdout:
                    raise AssertionError(huge.stdout + huge.stderr)
            finally:
                shutil.rmtree(folder, ignore_errors=True)

        def test_benefit():
            print("  benefit comparisons  on/off")
            for n in (1024, 4096, 10000):
                for name, records in (
                    ("ascending", ["%08d" % i for i in range(n)]),
                    ("identical", ["aaaaaaaa"] * n),
                    ("strict-descending", ["%08d" % i for i in range(n - 1, -1, -1)]),
                    ("two-halves", two_halves(n)),
                    ("quarters", quarters(n)),
                ):
                    on, on_stats = expect_fixed(records, 8, "on")
                    off, _off_stats = expect_fixed(records, 8, "off")
                    print("  n=%d %-18s on=%d off=%d ratio=%.3f" % (n, name, on, off, on / float(off)))
                    if name in ("ascending", "identical", "strict-descending"):
                        if on != n - 1 or on_stats["detect"] != n - 1:
                            raise AssertionError("%s n=%d on=%d" % (name, n, on))
                        if name == "strict-descending" and on_stats["batch_strict_descending"] != 1:
                            raise AssertionError(on_stats)
                        if name != "strict-descending" and on_stats["batch_ascending"] != 1:
                            raise AssertionError(on_stats)
                    elif on > off * 0.75:
                        raise AssertionError("%s n=%d saved too little on=%d off=%d" % (name, n, on, off))
                for seed in (1, 7, 42):
                    records = shuffled(n, seed, 8)
                    on, _stats = expect_fixed(records, 8, "on")
                    off, _off_stats = expect_fixed(records, 8, "off")
                    print("  n=%d random seed=%-2d   on=%d off=%d ratio=%.3f" % (n, seed, on, off, on / float(off)))
                    if on > off * 1.15:
                        raise AssertionError("random n=%d seed=%d on=%d off=%d" % (n, seed, on, off))

        case("cli_switch", test_cli_switch)
        case("shapes", test_shapes)
        case("tsv_stability", test_tsv_stability)
        case("distinct_and_count", test_distinct_and_count)
        case("prefix_suffix", test_prefix)
        case("plan_isolation", test_isolation)
        case("external_budgets", test_external)
        case("cleanup", test_cleanup)
        case("benefit", test_benefit)
    finally:
        shutil.rmtree(build, ignore_errors=True)

    if ALLOC_NOTE:
        print("NOTE alloc-tracking did not run under this build and is not counted as passed.")
    print("%d passed, %d failed" % (PASSED, FAILED))
    if FAILED:
        sys.exit(1)


def blocks(n, width, seed):
    values = []
    for start in range(0, n, width):
        values.append(list(range(start, min(n, start + width))))
    random.Random(seed).shuffle(values)
    flat = [item for block in values for item in block]
    return [fixed_key(item, 4) for item in flat]


def shuffled(n, seed, size):
    values = list(range(n))
    random.Random(seed).shuffle(values)
    if size == 8:
        return ["%08d" % value for value in values]
    return [fixed_key(value, size) for value in values]


def two_halves(n):
    half = n // 2
    return ["%08d" % value for value in list(range(half, n)) + list(range(half))]


def quarters(n):
    quarter = n // 4
    values = []
    for block in (2, 0, 3, 1):
        values.extend(range(block * quarter, (block + 1) * quarter))
    return ["%08d" % value for value in values]


def check_external(binary, count, size, min_rounds, label):
    patterns = {
        "sorted": ["%08d" % i for i in range(count)],
        "reverse": ["%08d" % i for i in range(count - 1, -1, -1)],
        "random": shuffled(count, 7, size),
    }
    for name, records in patterns.items():
        for adaptive in ("on", "off"):
            info = sort_fixed(binary, records, size, adaptive)
            rounds = int(info["rounds"])
            runs = int(info["runs"])
            if label == "memory" and (runs != 0 or rounds != 0):
                raise AssertionError(info)
            if label == "one-round" and (runs < 1 or rounds != 1):
                raise AssertionError(info)
            if label == "multi-round" and (rounds < min_rounds or runs <= int(info["fan_in_limit"])):
                raise AssertionError(info)
            if label == "memory" and adaptive == "on" and name in ("sorted", "reverse"):
                if int(info["run_comparisons"]) != count - 1:
                    raise AssertionError(info)
            print("  %s %s %s runs=%s rounds=%s peak=%s alloc=%s" % (
                label, name, adaptive, info["runs"], info["rounds"], info["peak"],
                info.get("alloc_peak") if info.get("alloc_tracked") == "1" else "not-run"))
    rows = [("k", "v%04d" % i) for i in range(count)]
    token = "adaptive=on"
    work = tempfile.mkdtemp(prefix="cs764-adapt-ext-")
    try:
        source = os.path.join(work, "in.tsv")
        output = os.path.join(work, "out.tsv")
        write_tsv(source, rows, "k\tp")
        distinct = run_driver(binary, ["sort-distinct", source, output, "0,1", token])
        if fields(result_line(distinct.stdout)).get("verified") != "1":
            raise AssertionError(distinct.stdout)
        expect = sorted(rows, key=lambda row: order_key(row, [0, 1]))
        if read_tsv(output) != expect:
            raise AssertionError(read_tsv(output)[:5])
        counted = run_driver(binary, ["sort-count-alloc", source, output, "0", "*", token])
        info = fields(result_line(counted.stdout))
        require_budget(info)
        if read_tsv(output) != [("k", str(count))]:
            raise AssertionError(read_tsv(output))
        shuffled_rows = [("k%02d" % (i % 5), "p%04d" % i) for i in range(count)]
        write_tsv(source, shuffled_rows, "k\tp")
        plain = run_driver(binary, ["sort-tsv-alloc", source, output, "0", token])
        info = fields(result_line(plain.stdout))
        require_budget(info)
        expect = sorted(shuffled_rows, key=lambda row: order_key(row, [0]))
        if read_tsv(output) != expect:
            raise AssertionError("plain external mismatch")
    finally:
        shutil.rmtree(work, ignore_errors=True)


def sort_fixed(binary, records, size, adaptive):
    work = tempfile.mkdtemp(prefix="cs764-adapt-fixed-")
    try:
        source = os.path.join(work, "in.txt")
        output = os.path.join(work, "out.txt")
        write_fixed(source, records)
        proc = run_driver(binary, [
            "sort-fixed", source, output, str(len(records)), str(size), "adaptive=" + adaptive,
        ])
        info = fields(result_line(proc.stdout))
        require_budget(info)
        if read_fixed(output) != sorted(records):
            raise AssertionError("fixed mismatch")
        stats = adaptive_stats(proc.stderr)
        if (adaptive == "on") != (stats["enabled"] == 1):
            raise AssertionError(stats)
        return info
    finally:
        shutil.rmtree(work, ignore_errors=True)


if __name__ == "__main__":
    main()
