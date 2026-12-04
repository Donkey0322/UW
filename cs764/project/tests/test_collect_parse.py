#!/usr/bin/env python3
"""Collector blocks stay separate when another sort prints sort-stats input=."""

import importlib.util
import os
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
PATH = os.path.join(ROOT, "bench", "collect_stats.py")
spec = importlib.util.spec_from_file_location("collect_stats", PATH)
collect = importlib.util.module_from_spec(spec)
spec.loader.exec_module(collect)


def main():
    text = "\n".join([
        "sort-stats input=10 output=10 comparisons=21 log2_n_factorial=21.7",
        "sort-stats-fields field_comparisons=21",
        "sort-stats-external runs=1 merge_rounds=0 fan_in=1",
        "sort-stats-external-comparisons run_generation=21 merge=0",
        "sort-stats-runs input=10 resident_rows=9 initial_disk_rows=1",
        "sort-stats input=400 output=400 comparisons=2500 log2_n_factorial=2886.1",
        "sort-stats-fields field_comparisons=2500",
        "sort-stats-external runs=12 merge_rounds=3 fan_in=4",
        "sort-stats-external-comparisons run_generation=2000 merge=500",
        "sort-stats-runs input=400 resident_rows=7 initial_disk_rows=393",
    ])
    info, blocks = collect.fields(text)
    if len(blocks) != 2:
        raise SystemExit("expected 2 blocks, got %d" % len(blocks))
    if blocks[0].get("input") != "10" or blocks[0].get("comparisons") != "21":
        raise SystemExit("first block was overwritten: %s" % blocks[0])
    if blocks[0].get("runs") != "1" or blocks[0].get("initial_disk_rows") != "1":
        raise SystemExit("first block lost its external stats: %s" % blocks[0])
    if blocks[1].get("input") != "400" or blocks[1].get("comparisons") != "2500":
        raise SystemExit("second block mixed with the first: %s" % blocks[1])
    if blocks[1].get("runs") != "12" or blocks[1].get("merge") != "500":
        raise SystemExit("second block lost its own stats: %s" % blocks[1])
    if info:
        raise SystemExit("loose stats leaked into the global row: %s" % info)
    print("PASS collect-parse")
    return 0


if __name__ == "__main__":
    sys.exit(main())
