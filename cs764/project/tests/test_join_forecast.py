#!/usr/bin/env python3
"""Peek must not drop pairs when a memory group spills."""

import os
import sys
import tempfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import test_external_sort as ext

for arg in sys.argv[1:]:
    if arg.startswith("--flags="):
        ext.FLAGS = arg.split("=", 1)[1]


def run_one(binary, work, label):
    proc = ext.run(binary, ["forecast-cases", work])
    text = proc.stdout + proc.stderr
    if proc.returncode != 0 or "FORECAST ok" not in proc.stdout:
        raise SystemExit("FAIL join-forecast %s: %s" % (label, text))
    if "EVIDENCE forecast end-rights-21 rows=42" not in proc.stdout:
        raise SystemExit("missing 42-row evidence: %s" % text)
    if label.startswith("4096") and "EVIDENCE spilled-peek rows=40 live_delta=" not in proc.stdout:
        raise SystemExit("4096 run did not spill before peek: %s" % text)
    print(proc.stdout.strip())
    print("PASS join-forecast %s" % label)


def main():
    work = tempfile.mkdtemp(prefix="cs764-forecast-")
    small = ext.compile_driver(os.path.join(work, "small"), 4096, 128)
    default = ext.compile_driver(os.path.join(work, "default"))
    run_one(small, work, "4096/128")
    run_one(default, work, "default")
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except Exception as exc:
        print("FAIL join-forecast: %s" % exc)
        sys.exit(1)
