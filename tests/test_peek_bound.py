#!/usr/bin/env python3
"""Bounded peek: a short rejected row must not retain a later long row."""

import os
import sys
import tempfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import test_external_sort as ext


def main():
    work = tempfile.mkdtemp(prefix="cs764-peek-")
    binary = ext.compile_driver(os.path.join(work, "build"))
    proc = ext.run(binary, ["peek-cases", work])
    text = proc.stdout + proc.stderr
    if proc.returncode != 0 or "PEEK ok" not in proc.stdout:
        raise SystemExit("FAIL peek-bound: %s" % text)
    print("PASS peek-bound")
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except Exception as exc:
        print("FAIL peek-bound: %s" % exc)
        sys.exit(1)
