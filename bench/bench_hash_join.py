#!/usr/bin/env python3
"""Operation counts, separate observer costs, and full-row correctness.

No wall-clock threshold; every operator has its own memory budget.
"""
import collections
import csv
import os
import random
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tests"))
import test_hash_join as t


def git(*args):
    return subprocess.check_output(["git"] + list(args), cwd=ROOT, text=True).strip()


def main():
    seed, budget = 714, 1000000
    base, dirty = git("rev-parse", "HEAD"), bool(git("status", "--porcelain"))
    report = []
    rng = random.Random(seed)
    with tempfile.TemporaryDirectory(prefix="hash-bench-") as work:
        binary = t.compile_driver(os.path.join(work, "build"), budget)
        unique_r = [("k%05d" % i, "R%d" % i) for i in range(600)]
        unique_l = [("k%05d" % i, "L%d" % i) for i in range(900)]
        shapes = [("unique", unique_l, unique_r),
                  ("duplicates", [(str(i % 19), "L%d" % i) for i in range(160)],
                   [(str(i % 19), "R%d" % i) for i in range(120)]),
                  ("NULL-payload", [(None if i % 11 == 0 else str(i % 23), None if i % 7 == 0 else "L%d" % i) for i in range(180)],
                   [(None if i % 13 == 0 else str(i % 23), "R%d" % i) for i in range(130)]),
                  ("constant", [("constant", "L%d" % i) for i in range(60)],
                   [("constant", "R%d" % i) for i in range(80)])]
        for name, left, right in shapes:
            rng.shuffle(left); rng.shuffle(right)
            output, stats, proc = t.run_case(binary, work, left, right)
            merge, _, mp = t.run_case(binary, work, left, right, mode="merge")
            assert collections.Counter(output) == collections.Counter(merge) == t.oracle(left, right, (0,), (0,))
            if name == "unique":
                assert int(stats["candidates"]) < len(left) * len(right) // 20, stats
            row = dict(shape=name, base_commit=base, dirty=int(dirty), seed=seed,
                       hash_budget=budget, left_sort_budget=budget, right_sort_budget=budget,
                       merge_budget=budget, oracle="PASS", sort_merge="PASS",
                       hash_exit=proc.returncode, sort_merge_exit=mp.returncode)
            row.update(stats); report.append(row)
            print("%s output=%s candidates=%s full_scan=%d equality=%s observer_cmp=%s observer_bytes=%s ledger=%s independent=%s exits=%d/%d oracle=PASS" %
                  (name, stats["output"], stats["candidates"], len(left)*len(right), stats["equality"],
                   stats["observer_comparisons"], stats["observer_bytes"], stats["ledger_peak"], stats["independent_peak"], proc.returncode, mp.returncode))
    folder = os.path.join(ROOT, "bench", "hash-join")
    os.makedirs(folder, exist_ok=True)
    with open(os.path.join(folder, "stats.csv"), "w", newline="") as handle:
        writer = csv.DictWriter(handle, fieldnames=list(report[0]), lineterminator="\n")
        writer.writeheader(); writer.writerows(report)
    print("Forced collision is tested separately; it can require build_rows * probe_rows candidate visits.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
