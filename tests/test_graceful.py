#!/usr/bin/env python3
"""Spill boundary and partial-merge checks.

The pass/fail evidence is spill rows, serialized bytes, and intermediate
rewrite bytes. Wall-clock is not a criterion.
"""

import os
import sys
import tempfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import test_external_sort as ext

for arg in sys.argv[1:]:
    if arg.startswith("--flags="):
        ext.FLAGS = arg.split("=", 1)[1]


def fixed_rows(count):
    return ["%08d" % ((i * 17) % 1000) for i in range(count)]


def measure(binary, work, count):
    folder = os.path.join(work, "n%d" % count)
    os.makedirs(folder, exist_ok=True)
    source = os.path.join(folder, "in.txt")
    output = os.path.join(folder, "out.txt")
    ext.write_fixed(source, fixed_rows(count))
    proc = ext.run(binary, ["sort-fixed", source, output, str(count), "8"])
    if proc.returncode != 0:
        raise AssertionError(proc.stdout + proc.stderr)
    info = ext.fields(ext.result_line(proc.stdout))
    disk = int(info["initial_disk_rows"])
    resident = int(info["resident_rows"])
    if disk + resident != count:
        raise AssertionError("identity %s" % info)
    if int(info["alloc_peak"]) > int(info["budget"]):
        raise AssertionError(info)
    expect = sorted(fixed_rows(count))
    got = ext.read_fixed(output)
    if got != expect:
        raise AssertionError("order mismatch at %d" % count)
    return info


def reference_passes(runs, inter_fan, final_fan):
    """Passes of the adjacent schedule for this fan-in pair.

    A pass touches only the runs needed to remove the excess, split into
    groups of at most the intermediate fan-in. Each pass rewrites a row at
    most once. The final stream is not included.
    """
    live = runs
    passes = 0
    while inter_fan >= 2 and live >= 2 and live > final_fan and passes <= runs:
        excess = live - final_fan
        groups = (excess + inter_fan - 2) // (inter_fan - 1)
        max_groups = live // 2
        if max_groups < 1:
            max_groups = 1
        if groups > max_groups:
            groups = max_groups
        if groups < 1:
            break
        want = excess
        cap = groups * (inter_fan - 1)
        if want > cap:
            want = cap
        touched = want + groups
        if touched > live:
            touched = live
        while groups > 1 and touched < (groups - 1) * inter_fan + 2:
            groups -= 1
            want = excess
            cap = groups * (inter_fan - 1)
            if want > cap:
                want = cap
            touched = want + groups
            if touched > live:
                touched = live
        reduce = touched - groups
        if reduce < 1 or live - reduce >= live:
            break
        live -= reduce
        passes += 1
    return passes


def check_distinct_schedule(binary, work):
    folder = os.path.join(work, "distinct300")
    os.makedirs(folder, exist_ok=True)
    source = os.path.join(folder, "in.tsv")
    output = os.path.join(folder, "out.tsv")
    rows = []
    for i in range(300):
        rows.append(["%04d" % ((i * 13) % 80), "v%03d" % (i % 17), "p" * (1 + (i % 5))])
    ext.write_tsv(source, rows, "a\tb\tpayload")
    proc = ext.run(binary, ["sort-distinct-alloc", source, output, "0,1,2"])
    if proc.returncode != 0:
        raise AssertionError(proc.stdout + proc.stderr)
    info = ext.fields(ext.result_line(proc.stdout))
    runs = int(info["runs"])
    inter_fan = int(info["intermediate_fan_in"])
    final_fan = int(info["fan_in_limit"])
    disk = int(info["initial_disk_rows"])
    inter = int(info["intermediate_out_rows"])
    rounds = int(info["rounds"])
    passes = reference_passes(runs, inter_fan, final_fan)
    if passes == 0 and inter != 0:
        raise AssertionError("rewrite without an intermediate pass: %s" % info)
    if passes > 0 and inter > disk * passes:
        raise AssertionError("rewrite exceeded the balanced schedule: %s passes=%d" % (
            info, passes))
    if runs > final_fan and rounds > passes + 1:
        raise AssertionError("rounds exceeded the balanced schedule: %s passes=%d" % (
            info, passes))
    print("schedule runs=%d intermediate_fan_in=%d final_fan_in=%d rounds=%d "
          "passes=%d inter_rows=%d disk_rows=%d" % (
              runs, inter_fan, final_fan, rounds, passes, inter, disk))


def main():
    work = tempfile.mkdtemp(prefix="cs764-grace-")
    out_dir = os.path.join(ext.SRC, "bench", "graceful")
    os.makedirs(out_dir, exist_ok=True)
    binary = ext.compile_driver(os.path.join(work, "small"), 4096, 128)
    rows = []
    last_fit = 0
    for count in range(1, 80):
        info = measure(binary, work, count)
        write = int(info["write_bytes"])
        if write == 0:
            last_fit = count
            if int(info["runs"]) != 0 or int(info["initial_disk_rows"]) != 0:
                raise AssertionError(info)
        rows.append(info)
        if last_fit and count > last_fit + 4 and int(info["runs"]) > 0:
            break
    if last_fit < 8:
        raise AssertionError("no in-memory capacity found")
    over = measure(binary, work, last_fit + 1)
    disk = int(over["initial_disk_rows"])
    resident = int(over["resident_rows"])
    # The first extra row spills the working-set gap, not the whole batch.
    # A later, larger input may end on disk; that is a separate check.
    if disk <= 0 or disk >= last_fit + 1 or disk >= resident:
        raise AssertionError("first overflow is not the working-set gap: %s" % over)
    if int(over["intermediate_out_rows"]) != 0:
        raise AssertionError("first overflow rewrote a merge level: %s" % over)
    page800 = ext.compile_driver(os.path.join(work, "page800"), 4096, 800)
    for count in (54, last_fit):
        wide = measure(page800, work, count)
        if int(wide["runs"]) != 0 or int(wide["write_bytes"]) != 0:
            raise AssertionError("page 800 spilled an in-memory input %d: %s" % (count, wide))
    check_distinct_schedule(page800, work)
    check_distinct_schedule(binary, work)

    # Fan-in boundary. Search until the initial run count passes the limit.
    seen = {}
    k_plus = None
    next_level = None
    previous = None
    counts = list(range(last_fit, 700, 20)) + [1000, 2000]
    for count in counts:
        info = measure(binary, work, count)
        seen[count] = info
        runs = int(info["runs"])
        limit = int(info["fan_in_limit"])
        inter = int(info["intermediate_out_rows"])
        disk_rows = int(info["initial_disk_rows"])
        if runs >= 2 and limit >= 1:
            inter_fan = int(info["intermediate_fan_in"])
            passes = reference_passes(runs, inter_fan, limit)
            if passes == 0 and inter != 0:
                raise AssertionError("rewrite without an intermediate pass: %s" % info)
            if passes > 0 and inter > disk_rows * passes:
                raise AssertionError(
                    "rewrite exceeded the balanced schedule: %s passes=%d" % (info, passes))
            if int(info["rounds"]) > passes + 1:
                raise AssertionError(
                    "rounds exceeded the balanced schedule: %s passes=%d" % (info, passes))
        if k_plus is None and limit >= 2 and runs == limit + 1 and inter > 0:
            # Rewriting the first K runs would move about (runs-1)/runs of
            # the disk rows. A two-run merge stays well under that.
            if inter * runs >= disk_rows * (runs - 1):
                raise AssertionError("K+1 rewrote a full group: %s" % info)
            k_plus = info
        if next_level is None and k_plus is not None and runs > limit + 1:
            next_level = info
        previous = info
    if k_plus is None:
        raise AssertionError("did not observe a K+1 run count")
    if next_level is None:
        raise AssertionError("did not observe the next merge level")

    sanitized = "sanitize" in ext.FLAGS or "fsanitize" in ext.FLAGS
    csv_path = os.path.join(out_dir, "boundary-sanitizer.csv" if sanitized else "boundary.csv")
    header = [
        "n", "runs", "rounds", "fan_in", "fan_in_limit", "intermediate_fan_in", "write_bytes",
        "initial_disk_rows", "resident_rows", "initial_disk_bytes",
        "intermediate_out_rows", "intermediate_out_bytes", "final_read_bytes",
        "run_comparisons", "merge_comparisons", "peak", "alloc_peak", "budget",
        "alloc_tracked",
    ]
    with open(csv_path, "w", encoding="ascii") as handle:
        handle.write(",".join(header) + "\n")
        for count in sorted(set(list(range(max(1, last_fit - 2), last_fit + 5)) + list(seen))):
            info = seen.get(count)
            if info is None:
                info = measure(binary, work, count)
            cells = []
            for name in header:
                if name == "n":
                    cells.append(str(count))
                    continue
                value = info.get(name, "")
                if name == "alloc_peak" and info.get("alloc_tracked") == "0":
                    value = "unmeasured"
                cells.append(str(value))
            handle.write(",".join(cells) + "\n")
    print("fit_through=%d first_overflow_disk=%d first_overflow_resident=%d" % (
        last_fit, disk, resident))
    print("k_plus runs=%s limit=%s intermediate_fan_in=%s inter_rows=%s disk_rows=%s" % (
        k_plus["runs"], k_plus["fan_in_limit"], k_plus["intermediate_fan_in"],
        k_plus["intermediate_out_rows"], k_plus["initial_disk_rows"]))
    print("next_level runs=%s rounds=%s intermediate_fan_in=%s final_fan_in=%s "
          "inter_rows=%s disk_rows=%s" % (
              next_level["runs"], next_level["rounds"],
              next_level["intermediate_fan_in"], next_level["fan_in_limit"],
              next_level["intermediate_out_rows"], next_level["initial_disk_rows"]))
    print("csv=%s" % csv_path)
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except Exception as exc:
        print("FAIL graceful: %s" % exc)
        sys.exit(1)
