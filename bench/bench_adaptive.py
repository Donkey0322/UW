#!/usr/bin/env python3
"""On/off comparison for the in-batch adaptive merge sort.

Writes bench/adaptive/stats.csv only. It does not replace baseline, after,
current, prev-forecast, or graceful measurements.
"""

import csv
import math
import os
import random
import re
import shutil
import subprocess
import sys
import tempfile

SRC = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(SRC, "bench", "adaptive", "stats.csv")
FLAGS = ""
for arg in sys.argv[1:]:
    if arg.startswith("--flags="):
        FLAGS = arg.split("=", 1)[1]

SOURCES = [
    "external_driver.cpp", "defs.cpp", "Assert.cpp", "Record.cpp",
    "Iterator.cpp", "Scan.cpp", "Sort.cpp", "Write.cpp", "Witness.cpp",
    "RunStore.cpp", "InStream.cpp", "Aggregate.cpp", "MergeJoin.cpp", "HashJoin.cpp", "Filter.cpp",
]
ADAPTIVE_RE = re.compile(
    r"sort-stats-adaptive enabled=(\d+) detect_comparisons=(\d+) "
    r"boundary_comparisons=(\d+) batch_ascending=(\d+) "
    r"batch_strict_descending=(\d+) skipped_merges=(\d+)"
)
COLUMNS = [
    "version", "distribution", "n", "seed", "budget", "page", "adaptive",
    "comparisons", "log2_n_factorial", "adaptive_enabled", "detect_comparisons",
    "boundary_comparisons", "batch_ascending", "batch_strict_descending",
    "skipped_merges", "peak", "runs", "rounds", "alloc_tracked", "alloc_peak",
]


def version():
    head = subprocess.run(
        ["git", "rev-parse", "--short", "HEAD"], cwd=SRC,
        stdout=subprocess.PIPE, stderr=subprocess.PIPE, universal_newlines=True)
    status = subprocess.run(
        ["git", "status", "--porcelain"], cwd=SRC,
        stdout=subprocess.PIPE, stderr=subprocess.PIPE, universal_newlines=True)
    label = head.stdout.strip() or "unknown"
    dirty = [line for line in status.stdout.splitlines() if not line.endswith("bench/adaptive/stats.csv")]
    if dirty:
        label += "-dirty"
    return label


def log2_factorial(n):
    if n < 2:
        return 0.0
    return sum(math.log2(k) for k in range(2, n + 1))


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
    if distribution == "identical":
        return ["aaaaaaaa"] * n
    if distribution == "strict-descending":
        return ["%08d" % i for i in range(n - 1, -1, -1)]
    if distribution == "two-halves":
        half = n // 2
        return ["%08d" % i for i in list(range(half, n)) + list(range(half))]
    if distribution == "quarters":
        quarter = n // 4
        values = []
        for block in (2, 0, 3, 1):
            values.extend(range(block * quarter, (block + 1) * quarter))
        return ["%08d" % i for i in values]
    values = list(range(n))
    random.Random(seed).shuffle(values)
    return ["%08d" % i for i in values]


def measure(binary, distribution, n, seed, budget, page, adaptive, label):
    work = tempfile.mkdtemp(prefix="cs764-bench-adapt-")
    try:
        source = os.path.join(work, "in.txt")
        output = os.path.join(work, "out.txt")
        with open(source, "w", encoding="ascii", newline="\n") as handle:
            for record in records_for(distribution, n, seed):
                handle.write(record + "\n")
        proc = subprocess.run(
            [binary, "sort-fixed", source, output, str(n), "8", "adaptive=" + adaptive],
            stdout=subprocess.PIPE, stderr=subprocess.PIPE, universal_newlines=True, timeout=180)
        if proc.returncode != 0:
            raise SystemExit(proc.stdout + proc.stderr)
        info = None
        for line in proc.stdout.splitlines():
            if line.startswith("RESULT "):
                info = fields(line)
        if info is None:
            raise SystemExit(proc.stdout)
        match = ADAPTIVE_RE.findall(proc.stderr)
        if len(match) != 1:
            raise SystemExit("missing adaptive stats for %s" % label)
        enabled, detect, boundary, ascending, descending, skipped = match[0]
        comparisons = int(info["run_comparisons"]) + int(info["merge_comparisons"])
        print("%s comparisons=%d peak=%s runs=%s rounds=%s" % (
            label, comparisons, info["peak"], info["runs"], info["rounds"]))
        return {
            "version": version(),
            "distribution": distribution,
            "n": n,
            "seed": seed,
            "budget": info["budget"],
            "page": page,
            "adaptive": adaptive,
            "comparisons": comparisons,
            "log2_n_factorial": "%.6f" % log2_factorial(n),
            "adaptive_enabled": enabled,
            "detect_comparisons": detect,
            "boundary_comparisons": boundary,
            "batch_ascending": ascending,
            "batch_strict_descending": descending,
            "skipped_merges": skipped,
            "peak": info["peak"],
            "runs": info["runs"],
            "rounds": info["rounds"],
            "alloc_tracked": info.get("alloc_tracked", "0"),
            "alloc_peak": info.get("alloc_peak", "") if info.get("alloc_tracked") == "1" else "not-run",
        }
    finally:
        shutil.rmtree(work, ignore_errors=True)


def main():
    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    build = tempfile.mkdtemp(prefix="cs764-bench-adapt-build-")
    rows = []
    try:
        default = compile_driver(os.path.join(build, "default"))
        page128 = compile_driver(os.path.join(build, "p128"), 4096, 128)
        page800 = compile_driver(os.path.join(build, "p800"), 4096, 800)
        jobs = []
        for n in (1024, 4096, 10000):
            for distribution in ("ascending", "identical", "strict-descending", "two-halves", "quarters"):
                jobs.append((default, distribution, n, 0, 100000000, 500000))
            for seed in (1, 7, 42):
                jobs.append((default, "random", n, seed, 100000000, 500000))
        for distribution in ("ascending", "strict-descending", "random"):
            jobs.append((page128, distribution, 80, 1, 4096, 128))
            jobs.append((page800, distribution, 200, 1, 4096, 800))
        for binary, distribution, n, seed, budget, page in jobs:
            for adaptive in ("on", "off"):
                label = "%s n=%d seed=%d %s" % (distribution, n, seed, adaptive)
                rows.append(measure(binary, distribution, n, seed, budget, page, adaptive, label))
    finally:
        shutil.rmtree(build, ignore_errors=True)
    with open(OUT, "w", encoding="ascii", newline="") as handle:
        writer = csv.DictWriter(handle, fieldnames=COLUMNS)
        writer.writeheader()
        writer.writerows(rows)
    print("wrote %s (%d rows)" % (OUT, len(rows)))


if __name__ == "__main__":
    main()
