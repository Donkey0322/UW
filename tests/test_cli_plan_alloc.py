#!/usr/bin/env python3
"""CLI plan-construction allocation failures in Test.cpp.

Renames Test.cpp's main, links a harness that fails WritePlan or outer
WitnessPlan object allocation, and checks unpaired operator-new counts.
Record::liveCount is not the check: these failures happen before any row
is read.
"""

import os
import shutil
import subprocess
import sys
import tempfile

SRC = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
FLAGS = ""
for arg in sys.argv[1:]:
    if arg.startswith("--flags="):
        FLAGS = arg.split("=", 1)[1]

SANITIZER = "sanitize" in FLAGS
SOURCES = [
    "defs.cpp",
    "Assert.cpp",
    "Record.cpp",
    "Iterator.cpp",
    "Scan.cpp",
    "Sort.cpp",
    "Write.cpp",
    "Witness.cpp",
    "InStream.cpp",
    "MergeJoin.cpp", "HashJoin.cpp",
    "Aggregate.cpp",
    "RunStore.cpp",
    "Filter.cpp",
]


def main():
    work = tempfile.mkdtemp(prefix="cs764-cli-plan-")
    try:
        staged = os.path.join(SRC, "build", "cli-plan-leak")
        os.makedirs(staged, exist_ok=True)
        with open(os.path.join(staged, "fixed.in"), "w", encoding="ascii", newline="\n") as handle:
            handle.write("b\na\n")
        with open(os.path.join(staged, "table.tsv"), "w", encoding="ascii", newline="\n") as handle:
            handle.write("k\nb\na\n")

        binary = os.path.join(work, "cli_plan_leak")
        cmd = ["g++", "-pthread", "-I" + SRC]
        if FLAGS:
            cmd.extend(FLAGS.split())
        else:
            cmd.extend(["-std=c++11", "-Wall", "-pedantic", "-O1"])
        cmd.extend([
            "-DCS764_CLI_MAIN=cs764_cli_main",
            "-o", binary,
            os.path.join(SRC, "tests", "test_cli_plan_leak.cpp"),
            os.path.join(SRC, "Test.cpp"),
        ])
        cmd.extend(os.path.join(SRC, name) for name in SOURCES)
        proc = subprocess.run(cmd, cwd=SRC, stdout=subprocess.PIPE,
                              stderr=subprocess.PIPE, universal_newlines=True)
        if proc.returncode != 0:
            print(proc.stderr)
            raise AssertionError("compile failed")

        run = subprocess.run([binary], cwd=SRC, stdout=subprocess.PIPE,
                             stderr=subprocess.PIPE, universal_newlines=True)
        text = run.stdout + run.stderr
        sys.stdout.write(text)

        if "NOTE operator-new failure injection was not run" in text:
            if run.returncode != 0:
                raise AssertionError("not-run path exited non-zero")
            print("NOTE operator-new failure injection was not run; not counted as passed")
            return

        if SANITIZER:
            raise AssertionError("sanitizer build should not replace operator new")
        if run.returncode != 0:
            raise AssertionError("cli plan leak harness failed")

        for name in ("fixed_write_plan", "tsv_write_plan", "tsv_outer_witness_plan"):
            line = None
            for entry in text.splitlines():
                if entry.startswith("CASE %s " % name):
                    line = entry
            if line is None:
                raise AssertionError("missing case %s" % name)
            if "cleaned=1" not in line:
                raise AssertionError(line)
            before = line.split("allocs_before=", 1)[1].split()[0]
            after = line.split("allocs_after=", 1)[1].split()[0]
            status = line.split("status=", 1)[1].split()[0]
            if status == "0" or before != after:
                raise AssertionError(line)
            print("EVIDENCE %s status=%s allocs %s -> %s" % (name, status, before, after))
        print("PASS cli_plan_alloc")
    finally:
        shutil.rmtree(work, ignore_errors=True)


if __name__ == "__main__":
    try:
        main()
    except Exception as exc:
        print("FAIL cli_plan_alloc: %s" % exc)
        sys.exit(1)
