#!/usr/bin/env python3
"""Cache-sized in-memory subruns.

Comparison counts must match cache on/off for the same adaptive setting.
Working-set bounds use Record::accountedBytes and two pointer windows.
CACHE_SIZE overrides rebuild the driver with -I before the project root.
"""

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
    "external_driver.cpp", "defs.cpp", "Assert.cpp", "Record.cpp",
    "Iterator.cpp", "Scan.cpp", "Sort.cpp", "Write.cpp", "Witness.cpp",
    "RunStore.cpp", "InStream.cpp", "Aggregate.cpp", "MergeJoin.cpp", "HashJoin.cpp", "Filter.cpp",
]

STAT_RE = re.compile(
    r"sort-stats input=(\d+) output=(\d+) produced=(\d+) comparisons=(\d+)"
)
SPLIT_RE = re.compile(
    r"sort-stats-external-comparisons run_generation=(\d+) merge=(\d+)"
)
CACHE_RE = re.compile(
    r"sort-stats-cache cache_enabled=(\d+) cache_size=(\d+) "
    r"cache_split_batches=(\d+) cache_subruns=(\d+) "
    r"cache_min_subrun_rows=(\d+) cache_max_subrun_rows=(\d+) "
    r"cache_workset_bound=(\d+) cache_inter_levels=(\d+) "
    r"cache_adaptive_bypass=(\d+) cache_fallbacks=(\d+) "
    r"cache_last_fallback=(\S+) cache_verify_enabled=(\d+) "
    r"cache_verified_blocks=(\d+) cache_verify_comparisons=(\d+) "
    r"cache_last_block_width=(\d+)"
)
ADAPTIVE_RE = re.compile(
    r"sort-stats-adaptive enabled=(\d+) detect_comparisons=(\d+) "
    r"boundary_comparisons=(\d+) batch_ascending=(\d+) "
    r"batch_strict_descending=(\d+) skipped_merges=(\d+)"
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


def write_header(directory, memory=None, page=None, cache=None):
    os.makedirs(directory, exist_ok=True)
    lines = []
    with open(os.path.join(SRC, "MemHierarchy.h"), "r", encoding="ascii") as handle:
        for line in handle:
            if memory is not None and line.startswith("#define MEMORY_SIZE"):
                lines.append("#define MEMORY_SIZE     %dUL\n" % memory)
            elif page is not None and line.startswith("#define HDD_PAGE_SIZE"):
                lines.append("#define HDD_PAGE_SIZE   %dUL\n" % page)
            elif cache is not None and line.startswith("#define CACHE_SIZE"):
                lines.append("#define CACHE_SIZE      %dUL\n" % cache)
            else:
                lines.append(line)
    with open(os.path.join(directory, "MemHierarchy.h"), "w", encoding="ascii") as handle:
        handle.writelines(lines)


def compile_driver(directory, memory=None, page=None, cache=None, verify=False):
    os.makedirs(directory, exist_ok=True)
    binary = os.path.join(directory, "external_driver")
    cmd = ["g++", "-pthread"]
    if memory is not None or page is not None or cache is not None:
        header = os.path.join(directory, "mem")
        write_header(header, memory if memory is not None else 100000000,
                     page if page is not None else 500000,
                     cache if cache is not None else 1000000)
        # Override include must precede the project root.
        cmd.append("-I" + header)
    cmd.append("-I" + SRC)
    if FLAGS:
        cmd.extend(FLAGS.split())
    else:
        cmd.extend(["-std=c++11", "-Wall", "-pedantic", "-O1"])
    if verify:
        cmd.append("-DCS764_CACHE_VERIFY")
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


def cache_stats(stderr):
    matches = CACHE_RE.findall(stderr)
    if len(matches) != 1:
        raise AssertionError("expected one sort-stats-cache line\n%s" % stderr)
    m = matches[0]
    return {
        "enabled": int(m[0]),
        "cache_size": int(m[1]),
        "split_batches": int(m[2]),
        "subruns": int(m[3]),
        "min_rows": int(m[4]),
        "max_rows": int(m[5]),
        "workset_bound": int(m[6]),
        "inter_levels": int(m[7]),
        "adaptive_bypass": int(m[8]),
        "fallbacks": int(m[9]),
        "last_fallback": m[10],
        "verify_enabled": int(m[11]),
        "verified": int(m[12]),
        "verify_comparisons": int(m[13]),
        "block_width": int(m[14]),
    }


def require_classified_keys(info):
    """PLAIN sort-fixed path: every compareKeys call is classified."""
    key = int(info["key_compares"])
    run = int(info["run_comparisons"])
    merge = int(info["merge_comparisons"])
    verify = int(info.get("cache_verify_comparisons", "0"))
    if key + int(info.get("ovc_comparisons", "0")) != run + merge + verify:
        raise AssertionError(
            "unclassified key compares: key=%d run=%d merge=%d verify=%d" % (
                key, run, merge, verify))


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
        if int(info["alloc_peak"]) > int(info["budget"]):
            raise AssertionError(info)
        return
    if SANITIZER:
        ALLOC_NOTE = True
        print("  NOT-RUN alloc-tracking; not counted as passed")
        return
    raise AssertionError("allocation tracking did not run")


def require_budget(info):
    if int(info["peak"]) > int(info["budget"]):
        raise AssertionError(info)
    if int(info["temps"]) != 0:
        raise AssertionError(info)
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
    return [tuple(None if cell == "\\N" else cell for cell in line.split("\t")) for line in text]


def order_key(row, keys):
    def one(value):
        return (0, "") if value is None else (1, value)
    return tuple(one(row[key]) for key in keys)


def shuffled(n, seed, size=8):
    values = list(range(n))
    random.Random(seed).shuffle(values)
    return ["%0*d" % (size, value) for value in values]


def sort_fixed(binary, records, size, adaptive="on", cache="on"):
    work = tempfile.mkdtemp(prefix="cs764-cache-")
    try:
        source = os.path.join(work, "in.txt")
        output = os.path.join(work, "out.txt")
        write_fixed(source, records)
        args = ["sort-fixed", source, output, str(len(records)), str(size),
                "adaptive=" + adaptive, "cache-runs=" + cache]
        proc = run(binary, args)
        if proc.returncode != 0:
            raise AssertionError(proc.stdout + proc.stderr)
        info = fields(result_line(proc.stdout))
        require_budget(info)
        require_classified_keys(info)
        if read_fixed(output) != sorted(records):
            raise AssertionError("oracle mismatch")
        comps, run_gen, merge = comparison_stats(proc.stderr)
        return info, comps, cache_stats(proc.stderr), proc.stderr
    finally:
        shutil.rmtree(work, ignore_errors=True)


def sort_cli(records, size, adaptive="on", cache="on"):
    work = tempfile.mkdtemp(prefix="cs764-cache-cli-")
    try:
        source = os.path.join(work, "in.txt")
        output = os.path.join(work, "out.txt")
        write_fixed(source, records)
        proc = run(TEST, [
            "--input", source, "--output", output,
            "--size", str(size), "--count", str(len(records)),
            "--adaptive", adaptive, "--cache-runs", cache,
        ])
        if proc.returncode != 0:
            raise AssertionError(proc.stderr)
        got = read_fixed(output)
        if got != sorted(records):
            raise AssertionError(got)
        comps, _run, _merge = comparison_stats(proc.stderr)
        return comps, cache_stats(proc.stderr)
    finally:
        shutil.rmtree(work, ignore_errors=True)


def main():
    if not os.path.isfile(TEST):
        print("FAIL missing Test.exe")
        sys.exit(1)
    build = tempfile.mkdtemp(prefix="cs764-cache-build-")
    try:
        default = compile_driver(os.path.join(build, "default"))
        tiny = compile_driver(os.path.join(build, "tiny"), cache=512)
        small = compile_driver(os.path.join(build, "small"), cache=1024)
        zero = compile_driver(os.path.join(build, "zero"), cache=0)
        one = compile_driver(os.path.join(build, "one"), cache=1)
        huge = compile_driver(os.path.join(build, "huge"), cache=100000000)
        page128 = compile_driver(os.path.join(build, "p128"), memory=4096, page=128, cache=512)
        page800 = compile_driver(os.path.join(build, "p800"), memory=4096, page=800, cache=512)
        # Separate observer build. Switch-matrix and bench stay on production.
        tiny_verify = compile_driver(os.path.join(build, "tiny-verify"),
                                     cache=512, verify=True)

        def test_cli_options():
            help_proc = run(TEST, ["--help"])
            if "--cache-runs" not in help_proc.stdout:
                raise AssertionError("help missing --cache-runs")
            bad = run(TEST, ["--cache-runs", "maybe", "--count", "1", "--size", "1"])
            if bad.returncode == 0 or "on or off" not in bad.stderr:
                raise AssertionError(bad.stderr)
            missing = run(TEST, ["--cache-runs"])
            if missing.returncode == 0:
                raise AssertionError(missing.stderr)
            records = ["c", "a", "b"]
            comps_on, stats_on = sort_cli(records, 1, "off", "on")
            comps_off, stats_off = sort_cli(records, 1, "off", "off")
            if comps_on != comps_off:
                raise AssertionError((comps_on, comps_off))
            if stats_on["enabled"] != 1 or stats_off["enabled"] != 0:
                raise AssertionError((stats_on, stats_off))

        def test_cache_params():
            records = shuffled(64, 1)
            for binary, label in ((zero, "0"), (one, "1")):
                info, comps, stats, _ = sort_fixed(binary, records, 8, "off", "on")
                if stats["subruns"] != 0 or stats["fallbacks"] < 1:
                    raise AssertionError("%s %s" % (label, stats))
                if stats["last_fallback"] not in ("cache_zero", "row_too_large", "below_two"):
                    raise AssertionError(stats)
            info_on, comps_on, stats_on, _ = sort_fixed(tiny, records, 8, "off", "on")
            _, comps_off, stats_off, _ = sort_fixed(tiny, records, 8, "off", "off")
            if comps_on != comps_off:
                raise AssertionError((comps_on, comps_off))
            if stats_on["split_batches"] < 1 or stats_on["subruns"] <= 1:
                raise AssertionError(stats_on)
            if stats_on["workset_bound"] > stats_on["cache_size"]:
                raise AssertionError(stats_on)
            # Production build must not pretend subruns were verified.
            if stats_on["verify_enabled"] != 0 or stats_on["verified"] != 0:
                raise AssertionError(stats_on)
            if int(info_on["cache_verify_comparisons"]) != 0:
                raise AssertionError(info_on)
            block = stats_on["block_width"]
            if block < 2:
                raise AssertionError(stats_on)
            expected_subruns = (64 + block - 1) // block
            if stats_on["subruns"] != expected_subruns:
                raise AssertionError(stats_on)
            if stats_on["min_rows"] < 1 or stats_on["max_rows"] > block:
                raise AssertionError(stats_on)
            _, _, stats_huge, _ = sort_fixed(huge, records, 8, "off", "on")
            if stats_huge["split_batches"] != 0 or stats_huge["subruns"] != 0:
                raise AssertionError(stats_huge)
            _, _, stats_small, _ = sort_fixed(small, records, 8, "off", "on")
            if stats_small["cache_size"] != 1024:
                raise AssertionError(stats_small)

        def test_correctness_shapes():
            samples = [
                [],
                ["q"],
                ["b", "a"],
                ["e", "a", "c", "b", "d"],
                ["%08d" % i for i in range(10)],
                ["%08d" % i for i in range(9, -1, -1)],
                ["zzzzzzzz"] * 7,
                shuffled(29, 3),
                shuffled(33, 9),
            ]
            for records in samples:
                for adaptive in ("on", "off"):
                    for cache in ("on", "off"):
                        sort_fixed(tiny, records, 8 if records and len(records[0]) == 8 else 1,
                                   adaptive, cache)

        def test_tsv_stability():
            rows = [("b", "first"), ("b", "second"), ("a", "x"), ("c", "y"), ("b", "third")]
            long_rows = [("k", "x" * 200), ("j", "y"), ("k", "z" * 50)]
            nulls = [(None, "a"), ("m", None), ("m", "b"), (None, None)]
            for adaptive in ("on", "off"):
                for cache in ("on", "off"):
                    for table, keys in ((rows, [0]), (long_rows, [0]), (nulls, [0, 1])):
                        work = tempfile.mkdtemp(prefix="cs764-cache-tsv-")
                        try:
                            source = os.path.join(work, "in.tsv")
                            output = os.path.join(work, "out.tsv")
                            write_tsv(source, table, "a\tb")
                            proc = run(tiny, [
                                "sort-tsv-alloc", source, output,
                                ",".join(str(k) for k in keys),
                                "adaptive=" + adaptive, "cache-runs=" + cache,
                            ])
                            if proc.returncode != 0:
                                raise AssertionError(proc.stdout + proc.stderr)
                            info = fields(result_line(proc.stdout))
                            require_budget(info)
                            expect = sorted(table, key=lambda row: order_key(row, keys))
                            if read_tsv(output) != expect:
                                raise AssertionError(read_tsv(output))
                        finally:
                            shutil.rmtree(work, ignore_errors=True)

        def test_switch_matrix():
            records = shuffled(128, 42)
            counts = {}
            for adaptive in ("on", "off"):
                for cache in ("on", "off"):
                    _, comps, stats, stderr = sort_fixed(tiny, records, 8, adaptive, cache)
                    counts[(adaptive, cache)] = comps
                    if cache == "on" and stats["split_batches"] < 1:
                        raise AssertionError(stats)
                    if adaptive == "on":
                        asc = ADAPTIVE_RE.search(stderr)
                        if asc is None:
                            raise AssertionError(stderr)
            if counts[("off", "on")] != counts[("off", "off")]:
                raise AssertionError(counts)
            if counts[("on", "on")] != counts[("on", "off")]:
                raise AssertionError(counts)
            # Adaptive n-1 paths still bypass cache partitioning.
            sorted_rows = ["%08d" % i for i in range(64)]
            _, comps, stats, _ = sort_fixed(tiny, sorted_rows, 8, "on", "on")
            if comps != 63 or stats["adaptive_bypass"] < 1:
                raise AssertionError((comps, stats))
            reverse = ["%08d" % i for i in range(63, -1, -1)]
            _, comps, stats, _ = sort_fixed(tiny, reverse, 8, "on", "on")
            if comps != 63 or stats["adaptive_bypass"] < 1:
                raise AssertionError((comps, stats))

        def test_partition_real():
            records = shuffled(100, 7)
            _, comps_on, stats, _ = sort_fixed(tiny, records, 8, "off", "on")
            _, comps_off, _, _ = sort_fixed(tiny, records, 8, "off", "off")
            if comps_on != comps_off:
                raise AssertionError((comps_on, comps_off))
            if stats["subruns"] <= 1:
                raise AssertionError(stats)
            if stats["verify_enabled"] != 0 or stats["verified"] != 0:
                raise AssertionError(stats)
            if stats["workset_bound"] > stats["cache_size"]:
                raise AssertionError(stats)
            block = stats["block_width"]
            # Sum of subrun lengths equals n.
            full = (stats["subruns"] - 1) * block
            tail = 100 - full
            if tail <= 0 or tail > block:
                raise AssertionError(stats)
            if stats["min_rows"] != min(block, tail) and stats["min_rows"] != tail:
                if stats["min_rows"] != tail and stats["min_rows"] != block:
                    raise AssertionError(stats)

        def test_subrun_observer():
            """Dedicated CS764_CACHE_VERIFY build checks blocks before merge-up."""
            records = shuffled(100, 7)
            info, comps_on, stats, _ = sort_fixed(tiny_verify, records, 8, "off", "on")
            _, comps_off, stats_off, _ = sort_fixed(tiny_verify, records, 8, "off", "off")
            if comps_on != comps_off:
                raise AssertionError((comps_on, comps_off))
            if stats["verify_enabled"] != 1:
                raise AssertionError(stats)
            if stats["subruns"] <= 1 or stats["verified"] != stats["subruns"]:
                raise AssertionError(stats)
            if stats["verify_comparisons"] < stats["subruns"]:
                raise AssertionError(stats)
            if int(info["cache_verify_comparisons"]) != stats["verify_comparisons"]:
                raise AssertionError(info)
            # Observer compares are classified separately from sort stats.
            if int(info["key_compares"]) != comps_on + stats["verify_comparisons"]:
                raise AssertionError(info)
            if stats_off["verify_enabled"] != 1 or stats_off["verified"] != 0:
                raise AssertionError(stats_off)

        def test_missing_args():
            work = tempfile.mkdtemp(prefix="cs764-cache-argc-")
            try:
                source = os.path.join(work, "in.txt")
                output = os.path.join(work, "out.txt")
                write_fixed(source, ["b", "a"])
                # sort-fixed without size: must ERROR with positive exit, not crash.
                missing_size = run(default, [
                    "sort-fixed", source, output, "2",
                ])
                if missing_size.returncode <= 0:
                    raise AssertionError(
                        "expected positive exit, got %s" % missing_size.returncode)
                if "ERROR" not in missing_size.stdout or "size" not in missing_size.stdout:
                    raise AssertionError(missing_size.stdout + missing_size.stderr)
                # sort-count without counted column.
                write_tsv(source, [("a", "1"), ("b", "2")], "k\tv")
                missing_count = run(default, [
                    "sort-count", source, output, "0",
                ])
                if missing_count.returncode <= 0:
                    raise AssertionError(
                        "expected positive exit, got %s" % missing_count.returncode)
                if "ERROR" not in missing_count.stdout:
                    raise AssertionError(missing_count.stdout + missing_count.stderr)
                if "counted" not in missing_count.stdout:
                    raise AssertionError(missing_count.stdout)
            finally:
                shutil.rmtree(work, ignore_errors=True)

        def test_prefix():
            for n, suffix in ((0, 3), (1, 2), (5, 4), (8, 0), (8, 3)):
                for kind in ("ascending", "strict-descending", "mixed"):
                    proc = run(tiny, ["prefix-sort", kind, str(n), str(suffix), "on"])
                    if proc.returncode != 0:
                        raise AssertionError(proc.stdout + proc.stderr)
                    info = prefix_line(proc.stdout)
                    if info["suffix"] != "1" or info["order"] != "1":
                        raise AssertionError(info)
            # Limit larger than vector is exercised via sortRows min(limit, size)
            # through prefix with n covering the whole owned vector.
            proc = run(tiny, ["prefix-sort", "mixed", "8", "0", "on"])
            if prefix_line(proc.stdout)["order"] != "1":
                raise AssertionError(proc.stdout)

        def test_oversized_row():
            # One long TSV string exceeds a tiny cache but fits default memory.
            rows = [("a", "x" * 400), ("b", "y"), ("c", "z")]
            work = tempfile.mkdtemp(prefix="cs764-cache-big-")
            try:
                source = os.path.join(work, "in.tsv")
                output = os.path.join(work, "out.tsv")
                write_tsv(source, rows, "k\tp")
                proc = run(tiny, [
                    "sort-tsv-alloc", source, output, "0",
                    "adaptive=off", "cache-runs=on",
                ])
                if proc.returncode != 0:
                    raise AssertionError(proc.stdout + proc.stderr)
                info = fields(result_line(proc.stdout))
                require_budget(info)
                stats = cache_stats(proc.stderr)
                if read_tsv(output) != sorted(rows, key=lambda row: order_key(row, [0])):
                    raise AssertionError(read_tsv(output))
                # May fallback or still partition short rows; must not crash.
                if stats["enabled"] != 1:
                    raise AssertionError(stats)
            finally:
                shutil.rmtree(work, ignore_errors=True)

        def test_external():
            for binary, count, size, min_rounds, label in (
                (default, 16, 8, 0, "memory"),
                (page128, 80, 8, 1, "one-round"),
                (page800, 200, 8, 2, "multi-round"),
            ):
                for name, records in (
                    ("sorted", ["%08d" % i for i in range(count)]),
                    ("reverse", ["%08d" % i for i in range(count - 1, -1, -1)]),
                    ("random", shuffled(count, 11)),
                ):
                    for adaptive in ("on", "off"):
                        for cache in ("on", "off"):
                            info, comps, stats, _ = sort_fixed(
                                binary, records, size, adaptive, cache)
                            rounds = int(info["rounds"])
                            runs = int(info["runs"])
                            if label == "memory" and (runs != 0 or rounds != 0):
                                raise AssertionError(info)
                            if label == "one-round" and (runs < 1 or rounds != 1):
                                raise AssertionError(info)
                            if label == "multi-round" and (
                                    rounds < min_rounds or runs <= int(info["fan_in_limit"])):
                                raise AssertionError(info)
                            print("  %s %s a=%s c=%s runs=%s rounds=%s peak=%s subruns=%s" % (
                                label, name, adaptive, cache, info["runs"], info["rounds"],
                                info["peak"], stats["subruns"]))
                # DISTINCT / COUNT with equal keys across partitions.
                work = tempfile.mkdtemp(prefix="cs764-cache-ext-")
                try:
                    rows = [("k", "v%04d" % i) for i in range(count)]
                    source = os.path.join(work, "in.tsv")
                    output = os.path.join(work, "out.tsv")
                    write_tsv(source, rows, "k\tp")
                    distinct = run(binary, [
                        "sort-distinct", source, output, "0,1",
                        "adaptive=on", "cache-runs=on",
                    ])
                    if fields(result_line(distinct.stdout)).get("verified") != "1":
                        raise AssertionError(distinct.stdout)
                    counted = run(binary, [
                        "sort-count-alloc", source, output, "0", "*",
                        "adaptive=on", "cache-runs=on",
                    ])
                    info = fields(result_line(counted.stdout))
                    require_budget(info)
                    if read_tsv(output) != [("k", str(count))]:
                        raise AssertionError(read_tsv(output))
                finally:
                    shutil.rmtree(work, ignore_errors=True)

        def test_cleanup():
            folder = tempfile.mkdtemp(prefix="cs764-cache-clean-")
            try:
                write_fixed(os.path.join(folder, "in.txt"),
                            ["%08d" % (i % 9) for i in range(80)])
                early = run(page128, ["early", os.path.join(folder, "in.txt"), "80", "8"])
                if early.returncode != 0 or "temps=0" not in early.stdout:
                    raise AssertionError(early.stdout + early.stderr)
                bad = run(page128, ["write-fail", os.path.join(folder, "in.txt"), "80", "8"])
                if bad.returncode == 0 or "TEMPS 0" not in bad.stdout:
                    raise AssertionError(bad.stdout + bad.stderr)
            finally:
                shutil.rmtree(folder, ignore_errors=True)

        def test_duplicate_option():
            work = tempfile.mkdtemp(prefix="cs764-cache-dup-")
            try:
                source = os.path.join(work, "in.txt")
                output = os.path.join(work, "out.txt")
                write_fixed(source, ["b", "a"])
                proc = run(default, [
                    "sort-fixed", source, output, "2", "1",
                    "adaptive=on", "adaptive=off",
                ])
                if proc.returncode <= 0 or "ERROR" not in proc.stdout:
                    raise AssertionError(proc.stdout + proc.stderr)
                proc = run(default, [
                    "sort-fixed", source, output, "2", "1",
                    "cache-runs=on", "cache-runs=off",
                ])
                if proc.returncode <= 0 or "ERROR" not in proc.stdout:
                    raise AssertionError(proc.stdout + proc.stderr)
            finally:
                shutil.rmtree(work, ignore_errors=True)

        case("cli_options", test_cli_options)
        case("cache_params", test_cache_params)
        case("correctness_shapes", test_correctness_shapes)
        case("tsv_stability", test_tsv_stability)
        case("switch_matrix", test_switch_matrix)
        case("partition_real", test_partition_real)
        case("subrun_observer", test_subrun_observer)
        case("missing_args", test_missing_args)
        case("prefix", test_prefix)
        case("oversized_row", test_oversized_row)
        case("external", test_external)
        case("cleanup", test_cleanup)
        case("duplicate_option", test_duplicate_option)
    finally:
        shutil.rmtree(build, ignore_errors=True)

    if ALLOC_NOTE:
        print("NOTE alloc-tracking did not run under this build and is not counted as passed.")
    print("%d passed, %d failed" % (PASSED, FAILED))
    if FAILED:
        sys.exit(1)


if __name__ == "__main__":
    main()
