#!/usr/bin/env python3
"""Records handed from Join to Sort are charged to that Sort instance."""

import os
import sys
import tempfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import test_external_sort as ext


def write_tsv(path, rows):
    with open(path, "w", encoding="ascii", newline="\n") as handle:
        handle.write("id\tv\n")
        for row in rows:
            handle.write("\t".join(row) + "\n")


def owner_line(text):
    for line in text.splitlines():
        if line.startswith("OWNER "):
            return ext.fields("RESULT " + line[len("OWNER "):])
    raise AssertionError("missing OWNER\n%s" % text)


def main():
    work = tempfile.mkdtemp(prefix="cs764-owner-")
    binary = ext.compile_driver(os.path.join(work, "build"))
    left = os.path.join(work, "left.tsv")
    right = os.path.join(work, "right.tsv")
    scan = os.path.join(work, "scan.tsv")
    filtered = os.path.join(work, "filter.tsv")
    write_tsv(left, [("%02d" % i, "a%d" % i) for i in range(20)])
    write_tsv(right, [("%02d" % i, "b%d" % i) for i in range(20)])
    write_tsv(scan, [("k%02d" % i, "v%d" % i) for i in range(20)])
    write_tsv(filtered, [("a" if i % 2 == 0 else "b", "v%d" % i) for i in range(20)])
    cases = {
        "scan-sort": (scan, right),
        "filter-sort": (filtered, right),
        "join-sort": (left, right),
        "sort-join": (left, right),
        "nested": (left, right),
    }
    sanitized = "sanitize" in ext.FLAGS or "fsanitize" in ext.FLAGS
    for kind, (src, other) in cases.items():
        proc = ext.run(binary, ["alloc-owner", kind, src, other])
        text = proc.stdout + proc.stderr
        if proc.returncode != 0:
            raise SystemExit("FAIL alloc-owner %s: %s" % (kind, text))
        info = owner_line(text)
        if sanitized:
            if info.get("tracked") != "0":
                raise SystemExit("sanitizer still tracked allocations: %s" % info)
            continue
        if info.get("tracked") != "1":
            raise SystemExit("%s was not tracked: %s" % (kind, info))
        ledger = int(info["ledger"])
        measured = int(info["measured"])
        if ledger != measured:
            raise SystemExit("%s ledger %d measured %d" % (kind, ledger, measured))
        if kind in ("join-sort", "nested", "scan-sort", "filter-sort"):
            if info.get("join_live") != "0" or info.get("joins") != "0":
                raise SystemExit("%s left join memory behind: %s" % (kind, info))
            if info.get("other_live") != "0":
                raise SystemExit("%s attributed another operator: %s" % (kind, info))
        if kind == "join-sort" and ledger < 1000:
            raise SystemExit("join rows were not adopted: %s" % info)
        if kind == "sort-join":
            if info.get("joins") != "1":
                raise SystemExit("sort-join lost the join: %s" % info)
    print("PASS alloc-owner")
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except Exception as exc:
        print("FAIL alloc-owner: %s" % exc)
        sys.exit(1)
