#!/usr/bin/env python3
"""Cache-runs on/off measurements.

Writes bench/cache-runs/stats.csv only. Comparison counts are expected to
match for the same adaptive setting; the optimization changes merge order,
not the number of key comparisons.
"""

import csv
import os
import random
import re
import shutil
import subprocess
import sys
import tempfile

SRC = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(SRC, "bench", "cache-runs", "stats.csv")
FLAGS = ""
for arg in sys.argv[1:]:
    if arg.startswith("--flags="):
        FLAGS = arg.split("=", 1)[1]

SOURCES = [
    "external_driver.cpp", "defs.cpp", "Assert.cpp", "Record.cpp",
    "Iterator.cpp", "Scan.cpp", "Sort.cpp", "Write.cpp", "Witness.cpp",
    "RunStore.cpp", "InStream.cpp", "Aggregate.cpp", "MergeJoin.cpp", "HashJoin.cpp", "Filter.cpp",
]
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
COLUMNS = [
    "version", "distribution", "n", "seed", "budget", "page", "cache_size",
    "adaptive", "cache_runs", "comparisons", "formula",
    "cache_subruns", "cache_min_subrun_rows", "cache_max_subrun_rows",
    "cache_workset_bound", "cache_inter_levels", "peak", "runs", "rounds",
    "alloc_tracked", "alloc_peak", "cache_verify_enabled",
    "key_compares", "cache_verify_comparisons",
]


def version():
    head = subprocess.run(
        ["git", "rev-parse", "--short", "HEAD"], cwd=SRC,
        stdout=subprocess.PIPE, stderr=subprocess.PIPE, universal_newlines=True)
    status = subprocess.run(
        ["git", "status", "--porcelain"], cwd=SRC,
        stdout=subprocess.PIPE, stderr=subprocess.PIPE, universal_newlines=True)
    label = head.stdout.strip() or "unknown"
    dirty = [line for line in status.stdout.splitlines()
             if "bench/cache-runs/stats.csv" not in line]
    if dirty:
        label += "-dirty"
    return label


def write_header(directory, memory, page, cache):
    os.makedirs(directory, exist_ok=True)
    lines = []
    with open(os.path.join(SRC, "MemHierarchy.h"), "r", encoding="ascii") as handle:
        for line in handle:
            if line.startswith("#define MEMORY_SIZE"):
                lines.append("#define MEMORY_SIZE     %dUL\n" % memory)
            elif line.startswith("#define HDD_PAGE_SIZE"):
                lines.append("#define HDD_PAGE_SIZE   %dUL\n" % page)
            elif line.startswith("#define CACHE_SIZE"):
                lines.append("#define CACHE_SIZE      %dUL\n" % cache)
            else:
                lines.append(line)
    with open(os.path.join(directory, "MemHierarchy.h"), "w", encoding="ascii") as handle:
        handle.writelines(lines)


def compile_driver(directory, memory, page, cache):
    os.makedirs(directory, exist_ok=True)
    binary = os.path.join(directory, "external_driver")
    header = os.path.join(directory, "mem")
    write_header(header, memory, page, cache)
    cmd = ["g++", "-pthread", "-I" + header, "-I" + SRC]
    if FLAGS:
        cmd.extend(FLAGS.split())
    else:
        cmd.extend(["-std=c++11", "-Wall", "-pedantic", "-O1"])
    cmd.extend(["-o", binary])
    cmd.extend(os.path.join(SRC, name) for name in SOURCES)
    proc = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE, universal_newlines=True)
    if proc.returncode != 0:
        raise SystemExit(proc.stderr)
    return binary


def fields(line):
    values = {}
    for part in line.split()[1:]:
        key, value = part.split("=", 1)
        values[key] = value
    return values


def records_for(distribution, n, seed):
    if distribution == "ascending":
        return ["%08d" % i for i in range(n)]
    if distribution == "strict-descending":
        return ["%08d" % i for i in range(n - 1, -1, -1)]
    if distribution == "two-halves":
        half = n // 2
        return ["%08d" % i for i in list(range(half, n)) + list(range(half))]
    values = list(range(n))
    random.Random(seed).shuffle(values)
    return ["%08d" % i for i in values]


def measure(binary, distribution, n, seed, budget, page, cache_size, adaptive, cache_runs):
    work = tempfile.mkdtemp(prefix="cs764-bench-cache-")
    try:
        source = os.path.join(work, "in.txt")
        output = os.path.join(work, "out.txt")
        with open(source, "w", encoding="ascii", newline="\n") as handle:
            for record in records_for(distribution, n, seed):
                handle.write(record + "\n")
        proc = subprocess.run(
            [binary, "sort-fixed", source, output, str(n), "8",
             "adaptive=" + adaptive, "cache-runs=" + cache_runs],
            stdout=subprocess.PIPE, stderr=subprocess.PIPE, universal_newlines=True, timeout=180)
        if proc.returncode != 0:
            raise SystemExit(proc.stdout + proc.stderr)
        info = None
        for line in proc.stdout.splitlines():
            if line.startswith("RESULT "):
                info = fields(line)
        if info is None:
            raise SystemExit(proc.stdout)
        match = CACHE_RE.findall(proc.stderr)
        if len(match) != 1:
            raise SystemExit("missing cache stats")
        m = match[0]
        comparisons = int(info["run_comparisons"]) + int(info["merge_comparisons"])
        verify_enabled = int(m[11])
        verify_comps = int(info.get("cache_verify_comparisons", m[13]))
        key_compares = int(info.get("key_compares", "0"))
        # Bench uses the production (observer-off) build.
        if verify_enabled != 0 or verify_comps != 0:
            raise SystemExit("bench must run without CS764_CACHE_VERIFY")
        if key_compares != comparisons + verify_comps:
            raise SystemExit("unclassified key compares")
        label = "%s n=%d cache=%d a=%s c=%s" % (distribution, n, cache_size, adaptive, cache_runs)
        print("%s comparisons=%d subruns=%s peak=%s verify=%d" % (
            label, comparisons, m[3], info["peak"], verify_enabled))
        return {
            "version": version(),
            "distribution": distribution,
            "n": n,
            "seed": seed,
            "budget": info["budget"],
            "page": page,
            "cache_size": cache_size,
            "adaptive": adaptive,
            "cache_runs": cache_runs,
            "comparisons": comparisons,
            "formula": "sum(accountedBytes)+2*k*sizeof(Record*)",
            "cache_subruns": m[3],
            "cache_min_subrun_rows": m[4],
            "cache_max_subrun_rows": m[5],
            "cache_workset_bound": m[6],
            "cache_inter_levels": m[7],
            "peak": info["peak"],
            "runs": info["runs"],
            "rounds": info["rounds"],
            "alloc_tracked": info.get("alloc_tracked", "0"),
            "alloc_peak": info.get("alloc_peak", "") if info.get("alloc_tracked") == "1" else "not-run",
            "cache_verify_enabled": verify_enabled,
            "key_compares": key_compares,
            "cache_verify_comparisons": verify_comps,
        }
    finally:
        shutil.rmtree(work, ignore_errors=True)


def main():
    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    build = tempfile.mkdtemp(prefix="cs764-bench-cache-build-")
    rows = []
    try:
        for cache in (512, 1024, 1000000):
            binary = compile_driver(os.path.join(build, "c%d" % cache), 100000000, 500000, cache)
            for n in (1024, 4096, 10000):
                for distribution, seed in (
                        ("random", 42),
                        ("ascending", 0),
                        ("strict-descending", 0),
                        ("two-halves", 0),
                ):
                    for adaptive in ("on", "off"):
                        for cache_runs in ("on", "off"):
                            rows.append(measure(
                                binary, distribution, n, seed,
                                100000000, 500000, cache, adaptive, cache_runs))
    finally:
        shutil.rmtree(build, ignore_errors=True)
    with open(OUT, "w", encoding="ascii", newline="") as handle:
        writer = csv.DictWriter(handle, fieldnames=COLUMNS)
        writer.writeheader()
        writer.writerows(rows)
    print("wrote %s (%d rows)" % (OUT, len(rows)))


if __name__ == "__main__":
    main()
