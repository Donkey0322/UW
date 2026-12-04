#!/usr/bin/env python3
"""Run the official CS764 tests stored in this repository.

The program finds the project from its own path, checks the vendored suite,
copies that suite under build/, and runs the suite Makefile there. A previous
log is not a result. "N of N" is not a result either: each expected test must
appear once as PASS in this run's stdout.
"""

import argparse
import fnmatch
import hashlib
import os
import shutil
import subprocess
import sys

# The nineteen programs the full run must execute. Names match tests/*.cpp.
FULL_TESTS = (
    "t01_scan",
    "t02_sort",
    "t03_sort_compound_key",
    "t04_sort_distinct",
    "t05_instream_distinct",
    "t06_sort_count",
    "t07_instream_count",
    "t08_count_column",
    "t09_inner_join",
    "t10_left_outer_join",
    "t11_right_outer_join",
    "t12_full_outer_join",
    "t13_left_semi_join",
    "t14_left_anti_join",
    "t15_union",
    "t16_intersect",
    "t17_difference",
    "t18_filter_eq",
    "t19_filter_is_null",
)

# Official RunTests prints UNSP. UNSUPPORTED is accepted so a spelled-out
# status cannot be ignored.
VERDICTS = ("PASS", "FAIL", "UNSP", "UNSUPPORTED")


def project_root():
    return os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def suite_dir(root=None):
    return os.path.join(root or project_root(), "tests", "public")


def read_manifest(suite):
    path = os.path.join(suite, "SHA256SUMS")
    rows = []
    with open(path, "r", encoding="utf-8") as handle:
        for line in handle:
            text = line.strip()
            if not text or text.startswith("#"):
                continue
            digest, rel = text.split(None, 1)
            rows.append((digest, rel.replace("\\", "/")))
    return rows


def verify_manifest(suite):
    """Check every official file named by SHA256SUMS. Does not follow a download."""
    problems = []
    try:
        rows = read_manifest(suite)
    except OSError as exc:
        return ["cannot read SHA256SUMS: %s" % exc]
    if not rows:
        return ["SHA256SUMS lists no official files"]
    for digest, rel in rows:
        parts = rel.split("/")
        if rel.startswith("/") or ".." in parts:
            problems.append("manifest path escapes the suite: %s" % rel)
            continue
        path = os.path.join(suite, *parts)
        if not os.path.isfile(path) or os.path.islink(path):
            problems.append("missing official file %s" % rel)
            continue
        hasher = hashlib.sha256()
        with open(path, "rb") as handle:
            for chunk in iter(lambda: handle.read(1 << 16), b""):
                hasher.update(chunk)
        if hasher.hexdigest() != digest:
            problems.append("SHA-256 mismatch %s" % rel)
    return problems


def catalog_from_suite(suite):
    folder = os.path.join(suite, "tests")
    names = []
    for entry in sorted(os.listdir(folder)):
        if entry.endswith(".cpp"):
            names.append(entry[:-4])
    return names


def check_catalog(names):
    if list(names) != list(FULL_TESTS):
        return ["vendored tests are not exactly t01-t19"]
    return []


def name_matches(test_name, prefix):
    """Official selection is a shell prefix: case name in <prefix>*."""
    return fnmatch.fnmatchcase(test_name, prefix + "*")


def select_tests(catalog, prefixes):
    """Return (chosen, missing). No prefixes selects the whole catalog.

    Every prefix must match at least one name. A miss is not dropped, and it
    does not widen the run to every test.
    """
    if not prefixes:
        return list(catalog), []
    chosen = []
    missing = []
    for prefix in prefixes:
        matched = [name for name in catalog if prefix and name_matches(name, prefix)]
        if not matched:
            missing.append(prefix)
            continue
        for name in matched:
            if name not in chosen:
                chosen.append(name)
    return chosen, missing


def parse_results(stdout):
    """Verdict lines from this run. A summary such as '19 of 19' is ignored."""
    found = []
    for line in stdout.splitlines():
        parts = line.split()
        if len(parts) < 2 or parts[0] not in VERDICTS:
            continue
        found.append((parts[0], parts[1]))
    return found


def judge(stdout, expected, returncode):
    """Problems that mean this run did not pass. Empty means it did.

    returncode is the official make process. Non-zero fails even when the
    captured text already shows a PASS for every expected test.
    """
    problems = []
    if returncode != 0:
        problems.append("official make exited %s" % returncode)
    seen = {}
    for verdict, name in parse_results(stdout):
        if name in seen:
            problems.append("duplicate result for %s" % name)
        seen[name] = verdict
        if verdict != "PASS":
            problems.append("%s %s" % (verdict, name))
    for name in expected:
        if name not in seen:
            problems.append("missing result for %s" % name)
    for name in seen:
        if name not in expected:
            problems.append("unexpected result for %s" % name)
    return problems


def copy_suite(suite, work):
    os.makedirs(work, exist_ok=True)
    for _digest, rel in read_manifest(suite):
        src = os.path.join(suite, *rel.split("/"))
        dst = os.path.join(work, *rel.split("/"))
        parent = os.path.dirname(dst)
        if parent:
            os.makedirs(parent, exist_ok=True)
        shutil.copyfile(src, dst)


def run_make(make_bin, work, engine, cxx, flags, prefixes, adapter=None):
    command = [
        make_bin, "-C", work, "test",
        "ENGINE=" + engine,
        "CXX=" + cxx,
    ]
    command.append("ENGINE_FLAGS=" + (flags or "-std=c++11") + " -pthread")
    command.append("ENGINE_LIBS=-pthread")
    if adapter:
        command.append("ADAPTER=" + os.path.abspath(adapter))
    if prefixes:
        command.append("TESTS=" + " ".join(prefixes))
    try:
        proc = subprocess.run(
            command,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            timeout=1800,
        )
    except subprocess.TimeoutExpired as exc:
        out = exc.stdout or b""
        err = exc.stderr or b""
        text = out.decode("utf-8", "replace")
        error = err.decode("utf-8", "replace")
        return 124, text, error + "\nofficial make timed out\n"
    return (
        proc.returncode,
        proc.stdout.decode("utf-8", "replace"),
        proc.stderr.decode("utf-8", "replace"),
    )


def write_text(path, text):
    parent = os.path.dirname(path)
    if parent:
        os.makedirs(parent, exist_ok=True)
    with open(path, "w", encoding="utf-8", newline="\n") as handle:
        handle.write(text)


def within(path, parent):
    path = os.path.abspath(path)
    parent = os.path.abspath(parent)
    try:
        return os.path.commonpath([path, parent]) == parent
    except ValueError:
        return False


def execute(engine, cxx, flags, work, prefixes, make_bin, adapter=None):
    root = project_root()
    suite = suite_dir(root)
    problems = verify_manifest(suite)
    if not problems:
        try:
            names = catalog_from_suite(suite)
        except OSError as exc:
            problems.append("cannot list vendored tests: %s" % exc)
            names = []
        else:
            problems.extend(check_catalog(names))
    if problems:
        return 2, problems, "", ""
    chosen, missing = select_tests(names, prefixes)
    if missing:
        return 2, ["no test matches \"%s\"" % prefix for prefix in missing], "", ""
    if not within(work, os.path.join(root, "build")):
        return 2, ["work directory must stay under build/"], "", ""
    if within(work, suite) or within(suite, work):
        return 2, ["work directory must not be the saved suite"], "", ""
    copy_suite(suite, work)
    stale = os.path.join(
        work, "build", os.path.basename(os.path.abspath(engine)), "last-run.txt")
    if os.path.isfile(stale):
        os.remove(stale)
    code, stdout, stderr = run_make(make_bin, work, engine, cxx, flags, prefixes, adapter)
    write_text(os.path.join(work, "runner-stdout.txt"), stdout)
    write_text(os.path.join(work, "runner-stderr.txt"), stderr)
    judged = judge(stdout, chosen, code)
    summary = [
        "returncode: %s" % code,
        "expected: %d" % len(chosen),
        "status: %s" % ("passed" if not judged else "failed"),
    ]
    if judged:
        summary.append("problems:")
        summary.extend("  " + item for item in judged)
    else:
        summary.append("passed:")
        summary.extend("  " + name for name in chosen)
    write_text(os.path.join(work, "runner-summary.txt"), "\n".join(summary) + "\n")
    if judged:
        return 1, judged, stdout, stderr
    return 0, [], stdout, stderr


def main(argv):
    parser = argparse.ArgumentParser(description="Run the vendored official tests.")
    parser.add_argument("--adapter", default=None, help="Project-owned EnginePlans.h directory.")
    parser.add_argument("--engine", default=None,
                        help="Engine source directory. Defaults to this project.")
    parser.add_argument("--cxx", default="g++")
    parser.add_argument("--flags", default="")
    parser.add_argument("--work", default=None,
                        help="Copy of the suite. Defaults to build/public-tests/plain.")
    parser.add_argument("--tests", nargs="*", default=[],
                        help="Official TESTS prefixes. Each one must match a test.")
    parser.add_argument("--make", default=os.environ.get("MAKE", "make"))
    args = parser.parse_args(argv)
    root = project_root()
    engine = os.path.abspath(args.engine or root)
    work = args.work or os.path.join(root, "build", "public-tests", "plain")
    if not os.path.isabs(work):
        work = os.path.join(root, work)
    status, problems, stdout, _stderr = execute(
        engine, args.cxx, args.flags, work, args.tests, args.make, args.adapter)
    for item in problems:
        print(item, file=sys.stderr)
    if status == 0:
        passed = [name for verdict, name in parse_results(stdout) if verdict == "PASS"]
        for name in passed:
            print("PASS %s" % name)
        print("public tests passed: %d" % len(passed))
    return status


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
