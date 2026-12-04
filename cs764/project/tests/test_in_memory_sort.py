#!/usr/bin/env python3
"""Independent checks for the in-memory merge sort.

The oracle for file input is Python's sorted(), compared as a full sequence
so duplicates and exact record bytes have to match. Monotonicity alone is
not the check. The driver under test is the C++ Test.exe binary.
"""

import math
import os
import random
import re
import resource
import shutil
import signal
import string
import subprocess
import sys
import tempfile

BINARY = os.path.abspath(sys.argv[1] if len(sys.argv) > 1 else "Test.exe")

# MemHierarchy.h: one sort's accounted working memory is 100000000 bytes.
MEMORY_SIZE = 100000000

STAT_RE = re.compile(
    r"sort-stats input=(\d+) output=(\d+) produced=(\d+) "
    r"comparisons=(\d+) log2_n_factorial=([0-9]+(?:\.[0-9]+)?)"
)
RATIO_RE = re.compile(
    r"sort-stats-ratio comparisons_over_log2_n_factorial=([0-9]+(?:\.[0-9]+)?)"
)

PASSED = 0
FAILED = 0
SAMPLES = []


def ceil_log2(n):
    if n <= 1:
        return 0
    bits = 0
    value = 1
    while value < n:
        value *= 2
        bits += 1
    return bits


def comparison_upper_bound(n):
    """Inclusive bound for adaptive batch sort.

    Detection can use N-1 comparisons and still fall through. The original
    merge tree then uses at most (N-1)*ceil(log2(N)), and each merge may
    spend one extra boundary comparison. There are at most N-1 merges.
    N < 2 does not compare. Adaptive off stays inside the smaller original
    bound. A quadratic sort of these sizes still lands above this one.
    """
    if n < 2:
        return 0
    return (n - 1) * (ceil_log2(n) + 2)


def log2_factorial(n):
    if n < 2:
        return 0.0
    total = 0.0
    for k in range(2, n + 1):
        total += math.log2(k)
    return total


def run(cwd, args, timeout=120):
    return subprocess.run(
        [BINARY] + args,
        cwd=cwd,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        universal_newlines=True,
        timeout=timeout,
    )


def write_records(path, records):
    with open(path, "w", encoding="ascii", newline="\n") as handle:
        for record in records:
            handle.write(record + "\n")


def read_records(path, size):
    with open(path, "rb") as handle:
        data = handle.read()
    if b"sort-stats" in data or b"error:" in data:
        raise AssertionError("diagnostic text was written into the output file")
    if data == b"":
        return []
    text = data.decode("ascii")
    lines = text.split("\n")
    if lines and lines[-1] == "":
        lines.pop()
    for line in lines:
        if len(line) != size:
            raise AssertionError(
                "record length %d != %d (%r)" % (len(line), size, line)
            )
    return lines


def check_stats(stderr, expected_n, comparisons_exact=None):
    matches = STAT_RE.findall(stderr)
    if len(matches) != 1:
        raise AssertionError("expected one sort-stats line, got %r\n%s" % (matches, stderr))
    inp, out, produced, comps_text, printed_log_text = matches[0]
    inp = int(inp)
    out = int(out)
    produced = int(produced)
    comps = int(comps_text)
    printed_log = float(printed_log_text)
    if not (inp == out == produced == expected_n):
        raise AssertionError(
            "stats input=%d output=%d produced=%d, expected %d"
            % (inp, out, produced, expected_n)
        )
    upper = comparison_upper_bound(expected_n)
    if comps > upper:
        raise AssertionError("comparisons %d exceed merge-sort bound %d" % (comps, upper))
    if expected_n < 2:
        if comps != 0:
            raise AssertionError("expected 0 comparisons for n=%d, got %d" % (expected_n, comps))
    elif comps < 1:
        raise AssertionError("expected at least one comparison for n=%d" % expected_n)
    if comparisons_exact is not None and comps != comparisons_exact:
        raise AssertionError(
            "comparisons %d != hand-checked %d" % (comps, comparisons_exact)
        )
    py_log = log2_factorial(expected_n)
    if abs(printed_log - py_log) > 1e-4 + 1e-6 * py_log:
        raise AssertionError(
            "printed log2(N!)=%.10f, python=%.10f" % (printed_log, py_log)
        )
    ratios = RATIO_RE.findall(stderr)
    if expected_n < 2:
        if ratios:
            raise AssertionError("ratio was printed for n=%d: %r" % (expected_n, ratios))
    else:
        if len(ratios) != 1:
            raise AssertionError("expected one ratio line, got %r" % (ratios,))
        ratio = float(ratios[0])
        expected_ratio = comps / printed_log
        if abs(ratio - expected_ratio) > 1e-4:
            raise AssertionError(
                "ratio %.10f != comparisons/log2(N!) %.10f" % (ratio, expected_ratio)
            )
    return comps, py_log


def note_sample(label, n, comps, log2f):
    SAMPLES.append((label, n, comps, log2f))


def sort_file(cwd, records, size, count, seed=None, adaptive=None):
    write_records(os.path.join(cwd, "in.txt"), records)
    args = [
        "--input", "in.txt",
        "--output", "out.txt",
        "--size", str(size),
        "--count", str(count),
    ]
    if adaptive is not None:
        args.extend(["--adaptive", adaptive])
    if seed is not None:
        args.extend(["--seed", str(seed)])
    proc = run(cwd, args)
    if proc.returncode != 0:
        raise AssertionError(
            "exit %s\nstderr:\n%s\nstdout:\n%s" % (proc.returncode, proc.stderr, proc.stdout)
        )
    actual = read_records(os.path.join(cwd, "out.txt"), size)
    expected = sorted(records[:count])
    if actual != expected:
        raise AssertionError("output mismatch\nactual=%r\nexpect=%r" % (actual, expected))
    return actual, proc.stderr


def case(name, fn):
    global PASSED, FAILED
    path = tempfile.mkdtemp(prefix="cs764-sort-")
    try:
        fn(path)
    except Exception as exc:
        FAILED += 1
        print("FAIL %s: %s" % (name, exc))
    else:
        PASSED += 1
        print("PASS %s" % name)
    finally:
        shutil.rmtree(path, ignore_errors=True)


def expect_cli_error(cwd, args):
    before = set(os.listdir(cwd))
    proc = run(cwd, args)
    after = set(os.listdir(cwd))
    if proc.returncode == 0:
        raise AssertionError("expected non-zero exit\nstdout:\n%s\nstderr:\n%s" % (proc.stdout, proc.stderr))
    if "error:" not in proc.stderr:
        raise AssertionError("missing error message:\n%s" % proc.stderr)
    if "sort-stats input=" in proc.stderr:
        raise AssertionError("failed command still reported sort stats:\n%s" % proc.stderr)
    new_files = []
    for name in after - before:
        full = os.path.join(cwd, name)
        if os.path.isfile(full):
            new_files.append(name)
    if new_files:
        raise AssertionError("error path created files: %r" % new_files)


def make_random(n, size, seed):
    rng = random.Random(seed)
    alphabet = string.ascii_lowercase
    return ["".join(rng.choice(alphabet) for _ in range(size)) for _ in range(n)]


def indexed_key(index, size):
    chars = []
    value = index
    for _ in range(size):
        chars.append(chr(ord("a") + (value % 26)))
        value //= 26
    return "".join(reversed(chars))


def test_bound_tighter_than_quadratic(_cwd):
    for n in (2, 3, 7, 10, 29, 100, 576, 1000):
        upper = comparison_upper_bound(n)
        if upper >= n * n:
            raise AssertionError("bound %d is not tighter than n^2 for n=%d" % (upper, n))
        if upper != (n - 1) * (ceil_log2(n) + 2):
            raise AssertionError("bound formula drifted for n=%d" % n)


def test_n0_file(cwd):
    _actual, stderr = sort_file(cwd, [], 8, 0)
    comps, log2f = check_stats(stderr, 0, comparisons_exact=0)
    note_sample("empty-file", 0, comps, log2f)


def test_n0_generate(cwd):
    proc = run(cwd, ["--count", "0", "--size", "4", "--seed", "1", "--output", "out.txt"])
    if proc.returncode != 0:
        raise AssertionError(proc.stderr)
    if read_records(os.path.join(cwd, "out.txt"), 4) != []:
        raise AssertionError("count 0 generated records")
    comps, log2f = check_stats(proc.stderr, 0, comparisons_exact=0)
    note_sample("generate-count-0", 0, comps, log2f)


def test_n0_ignores_file_body(cwd):
    _actual, stderr = sort_file(cwd, ["zzzz", "aaaa"], 4, 0)
    check_stats(stderr, 0, comparisons_exact=0)


def test_n1(cwd):
    _actual, stderr = sort_file(cwd, ["q"], 1, 1)
    comps, log2f = check_stats(stderr, 1, comparisons_exact=0)
    note_sample("single", 1, comps, log2f)


def test_n2_reverse(cwd):
    # Original merge sort, adaptive off. Two records take one comparison.
    _actual, stderr = sort_file(cwd, ["b", "a"], 1, 2, adaptive="off")
    comps, log2f = check_stats(stderr, 2, comparisons_exact=1)
    note_sample("reverse-pair", 2, comps, log2f)


def test_n3_hand(cwd):
    # Hand trace for the original stable bottom-up merge sort, adaptive off.
    # c a b is not strictly decreasing, so this exact count is the off path.
    #   width 1: compare c?a, emit a c; b stays. Sequence: a c b. (1)
    #   width 2: compare a?b (take a), compare c?b (take b), copy c. (2)
    #   total: 3. Result: a b c.
    actual, stderr = sort_file(cwd, ["c", "a", "b"], 1, 3, adaptive="off")
    if actual != ["a", "b", "c"]:
        raise AssertionError(actual)
    comps, log2f = check_stats(stderr, 3, comparisons_exact=3)
    note_sample("hand-c-a-b", 3, comps, log2f)


def test_n4_sorted(cwd):
    # Original merge sort, adaptive off. Already sorted a b c d.
    #   width 1: a?b, c?d. (2)
    #   width 2: a?c, b?c, then copy c d. (2)
    #   total: 4. The default path stops after 3 adjacent comparisons.
    _actual, stderr = sort_file(cwd, ["a", "b", "c", "d"], 1, 4, adaptive="off")
    comps, log2f = check_stats(stderr, 4, comparisons_exact=4)
    note_sample("sorted-four", 4, comps, log2f)


def test_n4_reverse(cwd):
    # Original merge sort, adaptive off. Reverse d c b a.
    #   width 1: d?c -> c d; b?a -> a b. Sequence: c d a b. (2)
    #   width 2: c?a take a, c?b take b, copy c d. (2)
    #   total: 4. The default path reverses the four pointers in 3 comparisons.
    _actual, stderr = sort_file(cwd, ["d", "c", "b", "a"], 1, 4, adaptive="off")
    comps, log2f = check_stats(stderr, 4, comparisons_exact=4)
    note_sample("reverse-four", 4, comps, log2f)


def test_n4_equal(cwd):
    # Original merge sort, adaptive off. All ties use the same 4 comparisons
    # as the sorted run and keep every duplicate. The default path stops at 3.
    actual, stderr = sort_file(cwd, ["a", "a", "a", "a"], 1, 4, adaptive="off")
    if actual != ["a", "a", "a", "a"]:
        raise AssertionError(actual)
    check_stats(stderr, 4, comparisons_exact=4)


def test_n7_mixed(cwd):
    records = ["m", "a", "z", "a", "b", "q", "a"]
    _actual, stderr = sort_file(cwd, records, 1, 7)
    comps, log2f = check_stats(stderr, 7)
    note_sample("mixed-seven", 7, comps, log2f)


def test_n10_sorted(cwd):
    records = [indexed_key(i, 4) for i in range(10)]
    _actual, stderr = sort_file(cwd, records, 4, 10)
    comps, log2f = check_stats(stderr, 10)
    note_sample("sorted-ten", 10, comps, log2f)


def test_n10_reverse(cwd):
    records = [indexed_key(i, 4) for i in range(9, -1, -1)]
    _actual, stderr = sort_file(cwd, records, 4, 10)
    comps, log2f = check_stats(stderr, 10)
    note_sample("reverse-ten", 10, comps, log2f)


def test_n29_identical(cwd):
    records = ["qqqq"] * 29
    actual, stderr = sort_file(cwd, records, 4, 29)
    if actual != records:
        raise AssertionError("duplicate count changed")
    comps, log2f = check_stats(stderr, 29)
    note_sample("identical-29", 29, comps, log2f)


def test_n29_long_prefix(cwd):
    records = []
    for i in range(29):
        records.append(("p" * 23) + chr(ord("a") + (i % 4)))
    random.Random(29).shuffle(records)
    _actual, stderr = sort_file(cwd, records, 24, 29)
    comps, log2f = check_stats(stderr, 29)
    note_sample("long-prefix-29", 29, comps, log2f)


def test_n100_many_dups(cwd):
    keys = ["aa", "bb", "cc", "dd"]
    records = [keys[i % 4] for i in range(100)]
    random.Random(100).shuffle(records)
    _actual, stderr = sort_file(cwd, records, 2, 100)
    comps, log2f = check_stats(stderr, 100)
    note_sample("many-dups-100", 100, comps, log2f)


def test_n576(cwd):
    records = make_random(576, 8, 576)
    _actual, stderr = sort_file(cwd, records, 8, 576)
    comps, log2f = check_stats(stderr, 576)
    note_sample("random-576", 576, comps, log2f)


def test_n1000(cwd):
    records = make_random(1000, 8, 1000)
    _actual, stderr = sort_file(cwd, records, 8, 1000)
    comps, log2f = check_stats(stderr, 1000)
    note_sample("random-1000", 1000, comps, log2f)


def test_sizes(cwd):
    for size, n, seed in ((1, 17, 11), (15, 9, 15), (64, 5, 64)):
        records = make_random(n, size, seed)
        _actual, stderr = sort_file(cwd, records, size, n)
        check_stats(stderr, n)


def test_count_cap(cwd):
    records = ["m", "a", "z", "b", "c"]
    actual, stderr = sort_file(cwd, records, 1, 3)
    if actual != ["a", "m", "z"]:
        raise AssertionError(actual)
    check_stats(stderr, 3)


def test_file_shorter_than_count(cwd):
    records = ["b", "a"]
    actual, stderr = sort_file(cwd, records, 1, 5)
    if actual != ["a", "b"]:
        raise AssertionError(actual)
    check_stats(stderr, 2, comparisons_exact=1)


def test_partial_trailing_record(cwd):
    # "abc" is one complete record. "xy" is shorter than size 3 and is dropped.
    with open(os.path.join(cwd, "in.txt"), "w", encoding="ascii", newline="\n") as handle:
        handle.write("abc\nxy\n")
    proc = run(cwd, ["--input", "in.txt", "--output", "out.txt", "--size", "3", "--count", "5"])
    if proc.returncode != 0:
        raise AssertionError(proc.stderr)
    actual = read_records(os.path.join(cwd, "out.txt"), 3)
    if actual != ["abc"]:
        raise AssertionError(actual)
    check_stats(proc.stderr, 1, comparisons_exact=0)


def test_seed_file_does_not_change_bytes(cwd):
    # Adaptive off: c a b is the original 3-comparison trace, and the seed
    # still must not change bytes read from the file.
    records = ["c", "a", "b"]
    write_records(os.path.join(cwd, "in.txt"), records)
    outputs = []
    for seed in (1, 99):
        out_name = "out-%d.txt" % seed
        proc = run(cwd, [
            "--input", "in.txt", "--output", out_name,
            "--size", "1", "--count", "3", "--seed", str(seed),
            "--adaptive", "off",
        ])
        if proc.returncode != 0:
            raise AssertionError(proc.stderr)
        outputs.append(read_records(os.path.join(cwd, out_name), 1))
        check_stats(proc.stderr, 3, comparisons_exact=3)
    if outputs[0] != outputs[1] or outputs[0] != ["a", "b", "c"]:
        raise AssertionError(outputs)


def test_seed_reproducible(cwd):
    args_a = ["--count", "40", "--size", "8", "--seed", "42", "--output", "a.txt"]
    args_b = ["--count", "40", "--size", "8", "--seed", "42", "--output", "b.txt"]
    first = run(cwd, args_a)
    second = run(cwd, args_b)
    if first.returncode != 0 or second.returncode != 0:
        raise AssertionError(first.stderr + second.stderr)
    a = read_records(os.path.join(cwd, "a.txt"), 8)
    b = read_records(os.path.join(cwd, "b.txt"), 8)
    if a != b or len(a) != 40 or a != sorted(a):
        raise AssertionError("same seed did not reproduce the sorted records")
    check_stats(first.stderr, 40)
    check_stats(second.stderr, 40)


def test_default_seed_is_one(cwd):
    omitted = run(cwd, ["--count", "25", "--size", "6", "--output", "omitted.txt"])
    explicit = run(cwd, ["--count", "25", "--size", "6", "--seed", "1", "--output", "explicit.txt"])
    if omitted.returncode != 0 or explicit.returncode != 0:
        raise AssertionError(omitted.stderr + explicit.stderr)
    if read_records(os.path.join(cwd, "omitted.txt"), 6) != read_records(os.path.join(cwd, "explicit.txt"), 6):
        raise AssertionError("omitted seed did not match --seed 1")


def test_different_seeds_differ(cwd):
    one = run(cwd, ["--count", "40", "--size", "8", "--seed", "1", "--output", "s1.txt"])
    two = run(cwd, ["--count", "40", "--size", "8", "--seed", "2", "--output", "s2.txt"])
    if one.returncode != 0 or two.returncode != 0:
        raise AssertionError(one.stderr + two.stderr)
    a = read_records(os.path.join(cwd, "s1.txt"), 8)
    b = read_records(os.path.join(cwd, "s2.txt"), 8)
    if a == b:
        raise AssertionError("different seeds produced the same records")
    if len(a) != 40 or len(b) != 40 or a != sorted(a) or b != sorted(b):
        raise AssertionError("generated output was not a full sorted run")
    check_stats(one.stderr, 40)


def test_equals_option_form(cwd):
    spaced = run(cwd, ["--count", "5", "--size", "3", "--seed", "9", "--output", "spaced.txt"])
    joined = run(cwd, ["--count=5", "--size=3", "--seed=9", "--output=joined.txt"])
    if spaced.returncode != 0 or joined.returncode != 0:
        raise AssertionError(spaced.stderr + joined.stderr)
    if read_records(os.path.join(cwd, "spaced.txt"), 3) != read_records(os.path.join(cwd, "joined.txt"), 3):
        raise AssertionError("equals form did not match spaced form")


def test_help(cwd):
    proc = run(cwd, ["--help", "--size", "0"])
    if proc.returncode != 0:
        raise AssertionError(proc.stderr)
    if "--count" not in proc.stdout or "--input" not in proc.stdout:
        raise AssertionError(proc.stdout)
    if os.path.exists(os.path.join(cwd, "output.txt")):
        raise AssertionError("help created output.txt")
    if "sort-stats input=" in proc.stderr:
        raise AssertionError(proc.stderr)


def test_memory_limit(cwd):
    proc = run(
        cwd,
        ["--count", "1", "--size", str(MEMORY_SIZE + 1), "--seed", "1", "--output", "out.txt"],
        timeout=180,
    )
    if proc.returncode == 0:
        raise AssertionError("oversized payload exited 0")
    if "MEMORY_SIZE" not in proc.stderr:
        raise AssertionError(proc.stderr)
    if "sort-stats input=" in proc.stderr:
        raise AssertionError("memory failure still printed success stats")
    if os.path.exists(os.path.join(cwd, "out.txt")):
        raise AssertionError("memory failure created an output file")


def limited_run(cwd, args, limit):
    def preexec():
        resource.setrlimit(resource.RLIMIT_FSIZE, (limit, limit))
        signal.signal(signal.SIGXFSZ, signal.SIG_IGN)

    return subprocess.run(
        [BINARY] + args,
        cwd=cwd,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        universal_newlines=True,
        timeout=120,
        preexec_fn=preexec,
    )


def test_write_limit_large(cwd):
    # 5000 records * (8 bytes + newline) = 45000 bytes. A 1024-byte file
    # limit stops the write well before that. SIGXFSZ is ignored so the
    # failed write returns an error instead of killing the process.
    proc = limited_run(
        cwd,
        ["--count", "5000", "--size", "8", "--seed", "1", "--output", "out.txt"],
        1024,
    )
    path = os.path.join(cwd, "out.txt")
    size = os.path.getsize(path) if os.path.exists(path) else -1
    print("write-limit-5000 exit=%s bytes=%s" % (proc.returncode, size))
    if proc.returncode == 0:
        raise AssertionError("truncated output reported success\n%s" % proc.stderr)
    if "cannot write output file" not in proc.stderr:
        raise AssertionError(proc.stderr)
    if size < 0 or size >= 45000:
        raise AssertionError("expected a short file, size=%s" % size)


def test_write_limit_flush_only(cwd):
    # 3 records * (1 byte + newline) = 6 bytes. That fits in the stdio
    # buffer, so fwrite and fputc succeed. RLIMIT_FSIZE 0 makes the
    # later flush fail.
    proc = limited_run(
        cwd,
        ["--count", "3", "--size", "1", "--seed", "1", "--output", "out.txt"],
        0,
    )
    path = os.path.join(cwd, "out.txt")
    size = os.path.getsize(path) if os.path.exists(path) else -1
    print("write-limit-flush exit=%s bytes=%s" % (proc.returncode, size))
    if proc.returncode == 0:
        raise AssertionError("flush failure reported success\n%s" % proc.stderr)
    if "cannot write output file" not in proc.stderr:
        raise AssertionError(proc.stderr)


def test_input_directory(cwd):
    os.mkdir(os.path.join(cwd, "subdir"))
    for count in ("5", "0"):
        proc = run(cwd, [
            "--input", "subdir", "--count", count, "--size", "1",
            "--output", "out.txt",
        ])
        if proc.returncode == 0:
            raise AssertionError("directory input with count %s succeeded" % count)
        if "cannot read input file" not in proc.stderr and "error:" not in proc.stderr:
            raise AssertionError(proc.stderr)
        if "sort-stats input=" in proc.stderr:
            raise AssertionError("directory input looked like an empty sort\n%s" % proc.stderr)
        if os.path.exists(os.path.join(cwd, "out.txt")):
            raise AssertionError("directory input created an output file")


def compiler_syntax(source, flags):
    proc = subprocess.run(
        ["c++", "-fsyntax-only", "-x", "c++"] + flags + ["-"],
        input=source,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
    )
    return proc.returncode == 0


def test_header_probe(_cwd):
    root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    makefile = open(os.path.join(root, "Makefile"), "r", encoding="utf-8").read()
    if r"printf '\043include <cstdio>\n'" not in makefile:
        raise AssertionError("Makefile probe does not use printf octal 043")
    if r"\#include <cstdio>" in makefile:
        raise AssertionError("Makefile still sends a backslash-hash include")

    produced = subprocess.check_output(
        ["/bin/sh", "-c", r"printf '\043include <cstdio>\n'"]
    )
    if produced != b"#include <cstdio>\n":
        raise AssertionError(repr(produced))

    sdk = subprocess.check_output(["xcrun", "--show-sdk-path"], universal_newlines=True).strip()
    header_dir = os.path.join(sdk, "usr", "include", "c++", "v1")
    good = b"#include <cstdio>\n"
    broken = b"\\#include <cstdio>\n"
    if not compiler_syntax(good, ["-nostdinc++", "-I", header_dir]):
        raise AssertionError("real include failed when the header path was present")
    if compiler_syntax(good, ["-nostdinc++"]):
        raise AssertionError("real include succeeded with C++ headers removed")
    if compiler_syntax(broken, ["-nostdinc++", "-I", header_dir]):
        raise AssertionError("backslash-hash include was accepted")

    listed = subprocess.run(
        ["make", "-np"],
        cwd=root,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        universal_newlines=True,
    )
    cppflags = ""
    for line in listed.stdout.splitlines():
        if line.startswith("CPPFLAGS ") or line.startswith("CPPFLAGS:="):
            cppflags = line
            break
    default_ok = compiler_syntax(good, [])
    uses_fallback = "-I$(SDK_CXX_INC)" in cppflags
    if default_ok and uses_fallback:
        raise AssertionError("fallback -I was added even though <cstdio> is on the default path: %s" % cppflags)
    if (not default_ok) and os.path.isfile(os.path.join(header_dir, "cstdio")) and not uses_fallback:
        raise AssertionError("missing <cstdio> did not enable the SDK fallback: %s" % cppflags)


def main():
    if not os.path.isfile(BINARY) or not os.access(BINARY, os.X_OK):
        print("FAIL missing executable %s" % BINARY)
        return 1
    print("binary %s" % BINARY)

    case("bound_is_tighter_than_quadratic", test_bound_tighter_than_quadratic)
    case("n0_empty_file", test_n0_file)
    case("n0_generate", test_n0_generate)
    case("n0_count_ignores_nonempty_file", test_n0_ignores_file_body)
    case("n1_zero_comparisons", test_n1)
    case("n2_reverse_one_comparison", test_n2_reverse)
    case("n3_hand_checked_comparisons", test_n3_hand)
    case("n4_sorted_hand_checked", test_n4_sorted)
    case("n4_reverse_hand_checked", test_n4_reverse)
    case("n4_all_equal_keeps_duplicates", test_n4_equal)
    case("n7_mixed_with_duplicates", test_n7_mixed)
    case("n10_already_sorted", test_n10_sorted)
    case("n10_reverse_sorted", test_n10_reverse)
    case("n29_all_identical", test_n29_identical)
    case("n29_long_common_prefix", test_n29_long_prefix)
    case("n100_many_duplicates", test_n100_many_dups)
    case("n576_random", test_n576)
    case("n1000_random", test_n1000)
    case("record_sizes_1_15_64", test_sizes)
    case("count_caps_file", test_count_cap)
    case("file_shorter_than_count", test_file_shorter_than_count)
    case("partial_trailing_record_dropped", test_partial_trailing_record)
    case("seed_does_not_change_file_records", test_seed_file_does_not_change_bytes)
    case("seed_reproducible", test_seed_reproducible)
    case("default_seed_matches_one", test_default_seed_is_one)
    case("different_seeds_differ", test_different_seeds_differ)
    case("equals_form_matches_spaced_form", test_equals_option_form)
    case("help_exits_zero", test_help)
    case("memory_payload_over_limit", test_memory_limit)
    case("write_error_file_size_limit", test_write_limit_large)
    case("write_error_on_flush", test_write_limit_flush_only)
    case("input_directory_is_not_eof", test_input_directory)
    case("header_probe_fallback", test_header_probe)

    error_cases = [
        ("error_count_negative", ["--count", "-1", "--size", "1", "--output", "out.txt"]),
        ("error_count_equals_negative", ["--count=-1", "--size", "1", "--output", "out.txt"]),
        ("error_count_not_a_number", ["--count", "abc", "--size", "1", "--output", "out.txt"]),
        ("error_count_float", ["--count", "1.5", "--size", "1", "--output", "out.txt"]),
        ("error_count_overflow", ["--count", "18446744073709551616", "--size", "1", "--output", "out.txt"]),
        ("error_count_missing", ["--count", "--size", "1"]),
        ("error_size_zero", ["--count", "0", "--size", "0", "--output", "out.txt"]),
        ("error_size_negative", ["--size", "-5", "--count", "1", "--output", "out.txt"]),
        ("error_size_too_wide", ["--size", "4294967296", "--count", "1", "--output", "out.txt"]),
        ("error_size_missing", ["--count", "1", "--size"]),
        ("error_seed_negative", ["--seed", "-1", "--count", "0", "--size", "1", "--output", "out.txt"]),
        ("error_seed_not_a_number", ["--seed", "abc", "--count", "0", "--size", "1", "--output", "out.txt"]),
        ("error_seed_too_wide", ["--seed", "4294967296", "--count", "0", "--size", "1", "--output", "out.txt"]),
        ("error_seed_missing", ["--count", "0", "--size", "1", "--seed"]),
        ("error_unknown_option", ["--count", "1", "--size", "1", "--bogus"]),
        ("error_unexpected_argument", ["--count", "1", "--size", "1", "extra"]),
        ("error_empty_input_path", ["--input", "", "--count", "1", "--size", "1", "--output", "out.txt"]),
        ("error_empty_output_path", ["--output", "", "--count", "0", "--size", "1"]),
        ("error_input_missing", ["--input", "missing.txt", "--count", "1", "--size", "1", "--output", "out.txt"]),
    ]
    for name, args in error_cases:
        case(name, lambda cwd, args=args: expect_cli_error(cwd, args))

    def error_output_directory(cwd):
        os.mkdir(os.path.join(cwd, "subdir"))
        expect_cli_error(cwd, ["--count", "1", "--size", "1", "--seed", "1", "--output", "subdir"])

    def error_output_missing_parent(cwd):
        missing = os.path.join("no-such-parent", "out.txt")
        expect_cli_error(cwd, ["--count", "1", "--size", "1", "--seed", "1", "--output", missing])

    case("error_output_is_directory", error_output_directory)
    case("error_output_missing_parent", error_output_missing_parent)

    print("summary cases=%d failed=%d" % (PASSED + FAILED, FAILED))
    for label, n, comps, log2f in SAMPLES:
        print(
            "SAMPLE %s n=%d comparisons=%d log2_n_factorial=%.6f"
            % (label, n, comps, log2f)
        )
    return 0 if FAILED == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
