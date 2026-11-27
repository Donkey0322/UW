#!/usr/bin/env python3
"""Record sort statistics for one engine build. Does not change the algorithm.

Binaries, override headers, and temporary inputs go under build/bench/.
The CSV written to the requested directory is the kept measurement.
"""

import csv
import hashlib
import os
import random
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SDK = "/Library/Developer/CommandLineTools/SDKs/MacOSX.sdk/usr/include/c++/v1"

DRIVER_SOURCES = [
    "external_driver.cpp", "defs.cpp", "Assert.cpp", "Record.cpp",
    "Iterator.cpp", "Scan.cpp", "Sort.cpp", "Write.cpp", "Witness.cpp",
    "RunStore.cpp", "InStream.cpp", "Aggregate.cpp", "MergeJoin.cpp", "HashJoin.cpp",
    "Filter.cpp",
]
QUERY_SOURCES = [
    "queries/QueryMain.cpp", "queries/QueryBuild.cpp",
    "queries/q01.cpp", "queries/q02.cpp", "queries/q03.cpp",
    "queries/q04.cpp", "queries/q05.cpp", "queries/q06.cpp",
] + [name for name in DRIVER_SOURCES if name != "external_driver.cpp"]


def cxx_flags(include):
    # The override header must precede the project -I so MEMORY_SIZE wins.
    flags = ["g++", "-pthread", "-std=c++11", "-O1", "-Wall"]
    if include:
        flags.append("-I" + include)
    flags.append("-I" + ROOT)
    if os.path.isdir(SDK):
        flags.append("-I" + SDK)
    return flags


def write_header(directory, memory, page):
    os.makedirs(directory, exist_ok=True)
    lines = []
    with open(os.path.join(ROOT, "MemHierarchy.h"), "r", encoding="ascii") as handle:
        for line in handle:
            if line.startswith("#define MEMORY_SIZE"):
                lines.append("#define MEMORY_SIZE     %dUL\n" % memory)
            elif line.startswith("#define HDD_PAGE_SIZE"):
                lines.append("#define HDD_PAGE_SIZE   %dUL\n" % page)
            else:
                lines.append(line)
    path = os.path.join(directory, "MemHierarchy.h")
    with open(path, "w", encoding="ascii") as handle:
        handle.writelines(lines)
    return directory


def compile_one(binary, sources, include):
    cmd = cxx_flags(include) + ["-o", binary] + [os.path.join(ROOT, name) for name in sources]
    proc = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE, universal_newlines=True)
    if proc.returncode != 0:
        sys.stderr.write(proc.stderr)
        raise SystemExit(proc.returncode)


def parse_pairs(body):
    info = {}
    for part in body.split():
        if "=" in part:
            key, value = part.split("=", 1)
            info[key] = value
    return info


def fields(text):
    """Split sort statistics into one block per SortIterator.

    A later `sort-stats input=` line closes the previous block. It must
    not overwrite that block's input or comparison counts.
    `sort-stats-runs input=` belongs to the block already open.
    """
    info = {}
    blocks = []
    current = None
    pending = None

    def close_current():
        nonlocal current
        if current is not None:
            blocks.append(current)
            current = None

    for line in text.splitlines():
        if "RESULT " in line:
            info.update(parse_pairs(line[line.find("RESULT ") + 7:]))
        if line.startswith("sort-stats input="):
            close_current()
            pending = parse_pairs(line[len("sort-stats "):])
            continue
        if line.startswith("sort-stats-external "):
            body = parse_pairs(line[len("sort-stats-external "):])
            if pending:
                merged = dict(pending)
                merged.update(body)
                body = merged
                pending = None
            close_current()
            current = body
            continue
        if line.startswith("sort-stats"):
            body = parse_pairs(line.split(" ", 1)[1] if " " in line else "")
            if current is not None:
                current.update(body)
            elif pending is not None:
                pending.update(body)
            else:
                info.update(body)
    close_current()
    if pending is not None:
        blocks.append(pending)
    return info, blocks


def run(binary, args):
    proc = subprocess.run([binary] + args, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                          universal_newlines=True)
    info, blocks = fields(proc.stdout + "\n" + proc.stderr)
    if proc.returncode != 0 and "error" not in info:
        info["error"] = (proc.stdout + proc.stderr).strip().splitlines()[-1:][0] if (proc.stdout or proc.stderr) else "fail"
    return proc.returncode, info, blocks


def write_fixed(path, rows, size):
    with open(path, "w", encoding="ascii") as handle:
        for row in rows:
            handle.write(row.ljust(size)[:size])


def write_tsv(path, header, rows):
    with open(path, "w", encoding="ascii", newline="\n") as handle:
        handle.write(header + "\n")
        for row in rows:
            handle.write("\t".join("\\N" if cell is None else cell for cell in row) + "\n")


def source_version():
    if not os.path.exists(os.path.join(ROOT, ".git")):
        return "unavailable"
    try:
        commit = subprocess.check_output(
            ["git", "rev-parse", "HEAD"], cwd=ROOT, text=True,
            stderr=subprocess.DEVNULL).strip()
        status = subprocess.check_output(
            ["git", "status", "--porcelain"], cwd=ROOT, text=True,
            stderr=subprocess.DEVNULL)
    except (OSError, subprocess.CalledProcessError):
        return "unavailable"
    if not status.strip():
        return commit
    blob = subprocess.check_output(["git", "diff", "HEAD"], cwd=ROOT)
    blob += b"\0" + status.encode("utf-8")
    listed = subprocess.check_output(
        ["git", "ls-files", "--others", "--exclude-standard"],
        cwd=ROOT, universal_newlines=True)
    for rel in listed.splitlines():
        if rel.startswith("bench/"):
            continue
        path = os.path.join(ROOT, rel)
        if not os.path.isfile(path):
            continue
        with open(path, "rb") as handle:
            blob += b"\0" + rel.encode("utf-8") + b"\0" + handle.read()
    digest = hashlib.sha256(blob).hexdigest()[:12]
    return commit + "-dirty-" + digest


def mark_unmeasured(row):
    if row.get("alloc_tracked") == "0":
        row["alloc_peak"] = "unmeasured"
        if row.get("peak") in ("0", ""):
            row["peak"] = "unmeasured"


def main():
    label = sys.argv[1]
    out_dir = sys.argv[2]
    os.makedirs(out_dir, exist_ok=True)
    work = os.path.join(ROOT, "build", "bench", label)
    data = os.path.join(work, "data")
    os.makedirs(data, exist_ok=True)
    version = source_version()
    configs = [
        ("default", None, None),
        ("m4096-p128", 4096, 128),
        ("m4096-p800", 4096, 800),
        ("m1048576-p4096", 1048576, 4096),
    ]
    rows_out = []
    failures = []
    for name, memory, page in configs:
        include = None
        if memory is not None:
            include = write_header(os.path.join(work, "hdr-" + name), memory, page)
        driver = os.path.join(work, "driver-" + name)
        query = os.path.join(work, "query-" + name)
        compile_one(driver, DRIVER_SOURCES, include)
        compile_one(query, QUERY_SOURCES, include)
        budget = "default" if memory is None else str(memory)
        page_text = "default" if page is None else str(page)
        fixed = ["%08d" % ((i * 17) % 1000) for i in range(400)]
        fixed_path = os.path.join(data, "fixed-mod17.txt")
        write_fixed(fixed_path, fixed, 8)
        tsv_path = os.path.join(data, "pairs.tsv")
        pairs = []
        for i in range(300):
            pairs.append(("%04d" % ((i * 13) % 80), "v%03d" % (i % 17), "p" * (1 + (i % 5))))
        write_tsv(tsv_path, "a\tb\tpayload", pairs)
        jobs = [
            ("fixed-plain", "PLAIN", "mod17-residue", "", [driver, "sort-fixed", fixed_path,
             os.path.join(data, "out-fixed.txt"), "400", "8"]),
            ("tsv-one", "PLAIN", "demo-tsv", "", [driver, "sort-tsv-alloc", tsv_path,
             os.path.join(data, "out-one.tsv"), "0"]),
            ("tsv-compound", "PLAIN", "demo-tsv", "", [driver, "sort-tsv-alloc", tsv_path,
             os.path.join(data, "out-two.tsv"), "1,0"]),
            ("distinct", "DISTINCT", "demo-tsv", "", [driver, "sort-distinct-alloc", tsv_path,
             os.path.join(data, "out-d.tsv"), "0,1,2"]),
            ("count", "COUNT", "demo-tsv", "", [driver, "sort-count-alloc", tsv_path,
             os.path.join(data, "out-c.tsv"), "1", "0"]),
        ]
        for seed in (1, 7, 42):
            order = list(range(400))
            random.Random(seed).shuffle(order)
            shuffled = ["%08d" % value for value in order]
            path = os.path.join(data, "shuffle-%d.txt" % seed)
            write_fixed(path, shuffled, 8)
            jobs.append(("shuffle-plain", "PLAIN", "shuffle-distinct", str(seed),
                         [driver, "sort-fixed", path,
                          os.path.join(data, "out-shuffle-%d.txt" % seed), "400", "8"]))
        demo = os.path.join(ROOT, "queries", "data")
        qargs = {
            "q2-filter-sort": ("Q2", [query, "--query", "2",
                               "--students", os.path.join(demo, "students.tsv"),
                               "--enrollment", os.path.join(demo, "enrollment.tsv"),
                               "--output", os.path.join(data, "q2.tsv")]),
            "q4-join-sort": ("Q4", [query, "--query", "4",
                             "--students", os.path.join(demo, "students.tsv"),
                             "--enrollment", os.path.join(demo, "enrollment.tsv"),
                             "--courses", os.path.join(demo, "courses.tsv"),
                             "--output", os.path.join(data, "q4.tsv")]),
        }

        def stamp(row, job, operator, distribution, seed):
            row["job"] = job
            row["operator"] = operator
            row["config"] = name
            row["label"] = label
            row["commit"] = version
            row["budget"] = budget
            row["page"] = page_text
            row["seed"] = seed
            row["distribution"] = distribution
            mark_unmeasured(row)

        for job, operator, distribution, seed, cmd in jobs:
            code, info, blocks = run(cmd[0], cmd[1:])
            if len(blocks) > 1:
                failures.append("%s %s emitted %d sort blocks" % (name, job, len(blocks)))
            elif len(blocks) == 1:
                # RESULT is the job summary. Fill only the stats it does not print,
                # including fwrite_bytes and serialized_run_bytes.
                for key, value in blocks[0].items():
                    if info.get(key, "") == "":
                        info[key] = value
            info["exit"] = str(code)
            stamp(info, job, operator, distribution, seed)
            rows_out.append(info)
            if code != 0:
                failures.append("%s %s exit %s %s" % (name, job, code, info.get("error", "")))
        for job, (operator, cmd) in qargs.items():
            code, info, blocks = run(cmd[0], cmd[1:])
            if code != 0:
                failures.append("%s %s exit %s %s" % (name, job, code, info.get("error", "")))
            if not blocks:
                info["exit"] = str(code)
                stamp(info, job, operator, "demo-tsv", "")
                rows_out.append(info)
            for index, block in enumerate(blocks):
                block["exit"] = str(code)
                stamp(block, "%s#%d" % (job, index), operator, "demo-tsv", "")
                rows_out.append(block)
    keys = [
        "commit", "label", "config", "budget", "page", "seed", "distribution",
        "operator", "job", "exit", "alloc_tracked", "alloc_peak",
    ]
    seen = set(keys)
    for row in rows_out:
        for key in row:
            if key not in seen:
                seen.add(key)
                keys.append(key)
    path = os.path.join(out_dir, "stats.csv")
    with open(path, "w", encoding="ascii", newline="") as handle:
        writer = csv.DictWriter(handle, fieldnames=keys, lineterminator="\n", extrasaction="ignore")
        writer.writeheader()
        for row in rows_out:
            writer.writerow({key: row.get(key, "") for key in keys})
    print(path)
    if failures:
        sys.stderr.write("expected-success jobs failed:\n")
        for item in failures:
            sys.stderr.write(item + "\n")
        raise SystemExit(1)


if __name__ == "__main__":
    main()
