#!/usr/bin/env python3
"""External merge sort checks.

Each configuration is a real rebuild. The driver is compiled against a
MemHierarchy.h whose MEMORY_SIZE and HDD_PAGE_SIZE replace the project
header. The engine reads those macros; the test does not pass a budget in
to an unused parameter.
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

SOURCES = [
    "external_driver.cpp",
    "defs.cpp",
    "Assert.cpp",
    "Record.cpp",
    "Iterator.cpp",
    "Scan.cpp",
    "Sort.cpp",
    "Write.cpp",
    "Witness.cpp",
    "RunStore.cpp",
    "InStream.cpp",
    "Aggregate.cpp",
    "MergeJoin.cpp", "HashJoin.cpp",
    "Filter.cpp",
]

PASSED = 0
FAILED = 0


def case(name, fn):
    global PASSED, FAILED
    try:
        fn()
    except Exception as exc:
        FAILED += 1
        print("FAIL %s: %s" % (name, exc))
    else:
        PASSED += 1
        print("PASS %s" % name)


def write_header(directory, memory, page):
    os.makedirs(directory, exist_ok=True)
    source = os.path.join(SRC, "MemHierarchy.h")
    lines = []
    with open(source, "r", encoding="ascii") as handle:
        for line in handle:
            if line.startswith("#define MEMORY_SIZE"):
                lines.append("#define MEMORY_SIZE     %dUL\n" % memory)
            elif line.startswith("#define HDD_PAGE_SIZE"):
                lines.append("#define HDD_PAGE_SIZE   %dUL\n" % page)
            else:
                lines.append(line)
    with open(os.path.join(directory, "MemHierarchy.h"), "w", encoding="ascii") as handle:
        handle.writelines(lines)


def compile_driver(directory, memory=None, page=None):
    os.makedirs(directory, exist_ok=True)
    binary = os.path.join(directory, "external_driver")
    cmd = ["g++", "-pthread"]
    if memory is not None:
        header = os.path.join(directory, "mem")
        write_header(header, memory, page)
        cmd.append("-I" + header)
    cmd.append("-I" + SRC)
    if FLAGS:
        cmd.extend(FLAGS.split())
    else:
        cmd.extend(["-std=c++11", "-Wall", "-pedantic", "-O1"])
    cmd.extend(["-o", binary])
    cmd.extend(os.path.join(SRC, name) for name in SOURCES)
    proc = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE, universal_newlines=True)
    if proc.returncode != 0:
        raise AssertionError(proc.stderr)
    return binary


def run(binary, args, timeout=60):
    return subprocess.run(
        [binary] + args,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        universal_newlines=True,
        timeout=timeout,
    )


def result_line(stdout):
    for line in stdout.splitlines():
        if line.startswith("RESULT "):
            return line
    raise AssertionError("missing RESULT\n%s" % stdout)


def fields(line):
    values = {}
    for part in line.split()[1:]:
        key, value = part.split("=", 1)
        values[key] = value
    return values


def require_budget(info):
    """Engine peak is the sort's own ledger. alloc_peak is operator new/new[]
    requested bytes during init and next, excluding the SortIterator and
    ScanIterator objects for as long as each one is alive. Both have to stay
    inside the budget. The ledger may sit a little above the measured peak
    when a charge is recorded for a buffer that has already been freed, but
    it must not miss a live request by more than the iterator-sized slack.
    """
    peak = int(info["peak"])
    budget = int(info["budget"])
    if peak > budget:
        raise AssertionError("peak %d exceeds budget %d" % (peak, budget))
    if int(info["temps"]) != 0:
        raise AssertionError("temporary directories left: %s" % info["temps"])
    if info.get("alloc_tracked") == "1":
        alloc = int(info["alloc_peak"])
        if alloc > budget:
            raise AssertionError(
                "measured allocations %d exceed budget %d; engine peak %d" % (alloc, budget, peak))
        if peak + 256 < alloc:
            raise AssertionError(
                "engine peak %d under-reports measured allocations %d" % (peak, alloc))


def write_fixed(path, records):
    with open(path, "w", encoding="ascii", newline="\n") as handle:
        for record in records:
            handle.write(record + "\n")


def read_fixed(path):
    with open(path, "r", encoding="ascii") as handle:
        lines = handle.read().split("\n")
    if lines and lines[-1] == "":
        lines.pop()
    return lines


def sort_fixed(binary, records, size):
    work = tempfile.mkdtemp(prefix="cs764-ext-")
    try:
        source = os.path.join(work, "in.txt")
        output = os.path.join(work, "out.txt")
        write_fixed(source, records)
        proc = run(binary, ["sort-fixed", source, output, str(len(records)), str(size)])
        if proc.returncode != 0:
            raise AssertionError(proc.stdout + proc.stderr)
        info = fields(result_line(proc.stdout))
        require_budget(info)
        got = read_fixed(output)
        if got != sorted(records):
            raise AssertionError("mismatch\n%s\n%s" % (got, sorted(records)))
        return info
    finally:
        shutil.rmtree(work, ignore_errors=True)


def write_tsv(path, rows, header="a\tb"):
    with open(path, "w", encoding="ascii", newline="\n") as handle:
        handle.write(header + "\n")
        for row in rows:
            cells = []
            for cell in row:
                cells.append("\\N" if cell is None else cell)
            handle.write("\t".join(cells) + "\n")


def read_tsv(path):
    with open(path, "r", encoding="ascii") as handle:
        text = handle.read().split("\n")
    if text and text[-1] == "":
        text.pop()
    rows = []
    for line in text:
        cells = []
        for cell in line.split("\t"):
            cells.append(None if cell == "\\N" else cell)
        rows.append(tuple(cells))
    return rows


def tsv_key(row, keys):
    def one(value):
        if value is None:
            return (0, "")
        return (1, value)
    return tuple(one(row[key]) for key in keys)


def execute_tsv(binary, rows, keys, witness=False, alloc=False, header=None):
    work = tempfile.mkdtemp(prefix="cs764-ext-")
    try:
        source = os.path.join(work, "in.tsv")
        output = os.path.join(work, "out.tsv")
        # The allocation path sorts Scan directly. A witness keeps its own
        # rows, so it is not part of that peak.
        if alloc and witness:
            raise AssertionError("allocation measurement includes a witness")
        if header is None:
            header = "k\tv" if alloc else "a\tb"
        write_tsv(source, rows, header)
        if alloc:
            mode = "sort-tsv-alloc"
        elif witness:
            mode = "witness-tsv"
        else:
            mode = "sort-tsv"
        proc = run(binary, [mode, source, output, ",".join(str(key) for key in keys)])
        if proc.returncode != 0:
            raise AssertionError(proc.stdout + proc.stderr)
        info = fields(result_line(proc.stdout))
        if "peak" in info:
            require_budget(info)
        elif int(info.get("temps", "0")) != 0:
            raise AssertionError(info)
        return info, read_tsv(output)
    finally:
        shutil.rmtree(work, ignore_errors=True)


def sort_tsv(binary, rows, keys, witness=False, alloc=False, header=None):
    info, got = execute_tsv(binary, rows, keys, witness, alloc, header)
    expect = sorted(rows, key=lambda row: tsv_key(row, keys))
    if got != expect:
        raise AssertionError("tsv mismatch\n%s\n%s" % (got, expect))
    if witness and info.get("verified") != "1":
        raise AssertionError(info)
    return info


def expect_error(binary, args, needle):
    before = tempfile.mkdtemp()
    os.rmdir(before)
    proc = run(binary, args)
    if proc.returncode == 0:
        raise AssertionError("expected failure\n" + proc.stdout)
    if needle not in proc.stdout:
        raise AssertionError(proc.stdout + proc.stderr)
    if "TEMPS" not in proc.stdout and "temps=" not in proc.stdout:
        raise AssertionError(proc.stdout)


def main():
    work = tempfile.mkdtemp(prefix="cs764-ext-build-")
    try:
        default = compile_driver(os.path.join(work, "default"))
        # The default numbers are written explicitly so this binary does not
        # depend on a stale object file. They match MemHierarchy.h.
        small = compile_driver(os.path.join(work, "small"), 4096, 128)
        multi = compile_driver(os.path.join(work, "multi"), 4096, 800)
        tight = compile_driver(os.path.join(work, "tight"), 420, 220)

        def test_no_spill():
            info = sort_fixed(default, ["b", "a", "c", "a"], 1)
            if info["runs"] != "0" or info["rounds"] != "0" or info["write_bytes"] != "0":
                raise AssertionError(info)
            if int(info["merge_comparisons"]) != 0:
                raise AssertionError(info)

        def test_one_round():
            records = ["%08d" % ((i * 17) % 80) for i in range(80)]
            info = sort_fixed(small, records, 8)
            runs = int(info["runs"])
            rounds = int(info["rounds"])
            fan = int(info["fan_in"])
            limit = int(info["fan_in_limit"])
            # The tail can stay resident, so one disk run plus that tail is
            # still a single merge round.
            resident = int(info.get("resident_rows", "0"))
            disk = int(info.get("initial_disk_rows", "0"))
            if runs < 1 or rounds != 1 or fan < 2 or disk + resident != 80:
                raise AssertionError(info)
            if resident > 0 and runs > limit:
                raise AssertionError(info)
            if int(info["write_bytes"]) <= 0 or int(info["read_bytes"]) <= 0:
                raise AssertionError(info)
            print("  one-round %s" % result_line("RESULT " + " ".join(
                "%s=%s" % item for item in info.items())))

        def test_fixed_budget_grows():
            def check(binary, count, label):
                records = ["%08d" % i for i in range(count)]
                info = sort_fixed(binary, records, 8)
                if info["input"] != str(count) or info["output"] != str(count):
                    raise AssertionError(info)
                if int(info["runs"]) < 1:
                    raise AssertionError("input did not spill: %s" % info)
                print("  %s n=%d runs=%s rounds=%s fan_in=%s fan_in_limit=%s "
                      "peak=%s alloc=%s budget=%s write=%s read=%s"
                      % (label, count, info["runs"], info["rounds"], info["fan_in"],
                         info["fan_in_limit"], info["peak"], info.get("alloc_peak"),
                         info["budget"], info["write_bytes"], info["read_bytes"]))
                return info

            for count in (80, 300, 500, 1000, 5000):
                check(small, count, "page128")
            wide = []
            for count in (100, 140, 200):
                wide.append(check(multi, count, "page800"))
            # 200 records at fan-in 2 or 3 cannot finish in a single streamed
            # merge. This is a required shape, not the first count that works.
            last = wide[-1]
            if int(last["runs"]) <= int(last["fan_in_limit"]) or int(last["rounds"]) < 2:
                raise AssertionError("200 records were not a multi-round merge: %s" % last)

        def test_same_result_under_two_budgets():
            records = ["%08d" % ((i * 17) % 80) for i in range(80)]
            left = tempfile.mkdtemp(prefix="cs764-ext-")
            right = tempfile.mkdtemp(prefix="cs764-ext-")
            try:
                write_fixed(os.path.join(left, "in.txt"), records)
                write_fixed(os.path.join(right, "in.txt"), records)
                a = run(default, ["sort-fixed", os.path.join(left, "in.txt"),
                                  os.path.join(left, "out.txt"), "80", "8"])
                b = run(small, ["sort-fixed", os.path.join(right, "in.txt"),
                                os.path.join(right, "out.txt"), "80", "8"])
                if a.returncode != 0 or b.returncode != 0:
                    raise AssertionError(a.stdout + b.stdout + a.stderr + b.stderr)
                if read_fixed(os.path.join(left, "out.txt")) != read_fixed(os.path.join(right, "out.txt")):
                    raise AssertionError("budgets disagreed")
                kept = fields(result_line(a.stdout))
                spilled = fields(result_line(b.stdout))
                require_budget(kept)
                require_budget(spilled)
                if kept["runs"] != "0" or kept["write_bytes"] != "0":
                    raise AssertionError("default budget spilled: %s" % kept)
                if int(spilled["runs"]) < 1 or int(spilled["write_bytes"]) <= 0:
                    raise AssertionError("small budget did not spill: %s" % spilled)
                if int(spilled.get("initial_disk_rows", "0")) + int(spilled.get("resident_rows", "0")) != 80:
                    raise AssertionError(spilled)
            finally:
                shutil.rmtree(left, ignore_errors=True)
                shutil.rmtree(right, ignore_errors=True)

        def test_edges():
            empty = sort_fixed(small, [], 4)
            if empty["runs"] != "0" or empty["input"] != "0":
                raise AssertionError(empty)
            single = sort_fixed(small, ["zzzz"], 4)
            if single["input"] != "1" or int(single["run_comparisons"]) != 0:
                raise AssertionError(single)
            # The tail may stay resident, so the last piece is not required
            # to be its own disk run. The output oracle still checks order.
            partial = ["%08d" % (i % 5) for i in range(60)]
            info = sort_fixed(small, partial, 8)
            if info["output"] != "60" or int(info["input"]) != 60:
                raise AssertionError(info)
            if int(info["runs"]) == 0 and int(info["write_bytes"]) != 0:
                raise AssertionError(info)

        def test_tsv_shapes():
            rows = []
            for i in range(24):
                key = "k%02d" % (i % 4)
                tail = "v%02d-%s" % (i, "x" * (3 + (i % 7)))
                rows.append((key, None if i % 5 == 0 else tail))
            rows.append((None, None))
            rows.append((None, "after-null"))
            info = sort_tsv(small, rows, [0])
            if info["input"] != str(len(rows)) or info["output"] != str(len(rows)):
                raise AssertionError(info)
            compound = [(("b", "a")), (("a", "c")), (("a", "b")), (("b", "a"))]
            # tuples above were accidental; use pairs
            compound = [("b", "2"), ("a", "9"), ("a", "1"), ("b", "2"), (None, "0"), ("a", None)]
            sort_tsv(small, compound, [1, 0], witness=True)
            sort_tsv(default, compound, [1, 0], witness=True)

        def test_stable_across_runs():
            rows = [("k", "first"), ("m", "x"), ("k", "second"), ("k", "third")]
            # Repeat the key often enough that equal keys land in different runs.
            wide = []
            for i in range(80):
                wide.append(("same", "row-%02d" % i))
            info = sort_tsv(small, wide, [0])
            if int(info["runs"]) < 2:
                raise AssertionError("equal keys stayed in one run: %s" % info)

        def test_repeat_and_early():
            folder = tempfile.mkdtemp(prefix="cs764-ext-")
            try:
                records = ["%08d" % (i % 9) for i in range(80)]
                write_fixed(os.path.join(folder, "in.txt"), records)
                early = run(small, ["early", os.path.join(folder, "in.txt"), "80", "8"])
                if early.returncode != 0:
                    raise AssertionError(early.stdout + early.stderr)
                again = run(small, ["repeat", os.path.join(folder, "in.txt"), "80", "8"])
                if again.returncode != 0:
                    raise AssertionError(again.stdout + again.stderr)
            finally:
                shutil.rmtree(folder, ignore_errors=True)

        def test_format_and_errors():
            proc = run(default, ["roundtrip"])
            if proc.returncode != 0:
                raise AssertionError(proc.stdout + proc.stderr)
            proc = run(default, ["corrupt"])
            if proc.returncode != 0:
                raise AssertionError(proc.stdout + proc.stderr)
            folder = tempfile.mkdtemp(prefix="cs764-ext-")
            try:
                write_fixed(os.path.join(folder, "in.txt"), ["%08d" % i for i in range(80)])
                bad = run(small, ["write-fail", os.path.join(folder, "in.txt"), "80", "8"])
                if bad.returncode == 0 or "cannot write run" not in bad.stdout:
                    raise AssertionError(bad.stdout + bad.stderr)
                huge = run(small, ["oversize", "5000"])
                if huge.returncode == 0 or "does not fit in MEMORY_SIZE" not in huge.stdout:
                    raise AssertionError(huge.stdout + huge.stderr)
            finally:
                shutil.rmtree(folder, ignore_errors=True)

        def test_official_shape_stays_in_memory():
            # Same rows and key positions as the official t02 and t03 queries:
            # Witness(Sort(Witness(Scan))). Eight rows fit in the default budget.
            students = [
                ("1007", "Gus", "senior"),
                ("1003", "Cat", "junior"),
                ("1001", "Ann", "junior"),
                ("1005", "Eve", "junior"),
                ("1002", "Bob", "senior"),
                ("1004", "Dan", "sophomore"),
                ("1011", "Anna", "senior"),
                (None, "Kim", "junior"),
            ]
            header = "id\tname\tyear"
            for keys in ([0], [2, 1]):
                info = sort_tsv(default, students, keys, witness=True, header=header)
                if info["runs"] != "0" or info["write_bytes"] != "0" or info["read_bytes"] != "0":
                    raise AssertionError(info)
                if info["input"] != "8" or info["output"] != "8":
                    raise AssertionError(info)
                print("  in-memory keys=%s runs=%s write_bytes=%s read_bytes=%s peak=%s"
                      % (",".join(str(key) for key in keys), info["runs"],
                         info["write_bytes"], info["read_bytes"], info["peak"]))

        def test_writer_reservation_boundary():
            # same<TAB>row-NNN plus one 1000-character field. Page 800 makes
            # the writer large enough that reserving it would spill a batch
            # that still fits in memory, and the merge then does not fit.
            # 27-32 shorts still fit with no spill. 33 and 80 do not, and
            # must spill without getting stuck after the reservation is dropped.
            sanitized = "sanitize" in FLAGS
            long_row = ("same", "z" * 1000)

            def shorts(count):
                return [("same", "row-%03d" % i) for i in range(count)]

            def show(label, info):
                alloc = "off"
                if not sanitized and info.get("alloc_tracked") == "1":
                    alloc = info["alloc_peak"]
                print("  %s runs=%s rounds=%s write=%s read=%s peak=%s alloc=%s"
                      % (label, info["runs"], info["rounds"], info["write_bytes"],
                         info["read_bytes"], info["peak"], alloc))

            for binary, page in ((small, 128), (multi, 800)):
                for place in ("start", "middle", "end"):
                    head = shorts(20)
                    if place == "start":
                        rows = [long_row] + head
                    elif place == "end":
                        rows = head + [long_row]
                    else:
                        rows = head[:10] + [long_row] + head[10:]
                    info = sort_tsv(binary, rows, [0], alloc=True, header="a\tb")
                    if info["runs"] != "0" or info["write_bytes"] != "0" or info["read_bytes"] != "0":
                        raise AssertionError("page %d %s spilled: %s" % (page, place, info))
                    show("page%d %s" % (page, place), info)

            for count in range(27, 33):
                info = sort_tsv(multi, shorts(count), [0], alloc=True, header="a\tb")
                if info["runs"] != "0" or info["write_bytes"] != "0" or info["read_bytes"] != "0":
                    raise AssertionError("page 800 count %d spilled: %s" % (count, info))
                show("page800 shorts=%d" % count, info)

            for count in (33, 80):
                info = sort_tsv(multi, shorts(count), [0], alloc=True, header="a\tb")
                if int(info["runs"]) < 1 or int(info["write_bytes"]) <= 0:
                    raise AssertionError("page 800 count %d did not spill: %s" % (count, info))
                if info["input"] != str(count) or info["output"] != str(count):
                    raise AssertionError(info)
                show("page800 spill shorts=%d" % count, info)

        def test_directory_reservation_boundary():
            # 32 short rows already fill 4096. One more field, placed at the
            # start, middle, or end, forces a spill. Lengths sit on libc++
            # capacity boundaries so a short field cannot fail while a longer
            # one succeeds. The first spill has to reserve the directory
            # string as well as the page-800 writer.
            sanitized = "sanitize" in FLAGS
            lengths = (23, 31, 47, 63, 71, 72, 79, 80)

            def shorts(count):
                return [("same", "row-%03d" % i) for i in range(count)]

            for length in lengths:
                long_row = ("same", "z" * length)
                for place in ("start", "middle", "end"):
                    head = shorts(32)
                    if place == "start":
                        rows = [long_row] + head
                    elif place == "end":
                        rows = head + [long_row]
                    else:
                        rows = head[:16] + [long_row] + head[16:]
                    info = sort_tsv(multi, rows, [0], alloc=True, header="a\tb")
                    if info["input"] != "33" or info["output"] != "33":
                        raise AssertionError(info)
                    if int(info["runs"]) < 1 or int(info["write_bytes"]) <= 0:
                        raise AssertionError("length %d %s did not spill: %s"
                                             % (length, place, info))
                    if int(info["peak"]) > 4096:
                        raise AssertionError(info)
                    if sanitized:
                        if info.get("alloc_tracked") != "0":
                            raise AssertionError(info)
                        alloc = "off"
                    else:
                        if info.get("alloc_tracked") != "1":
                            raise AssertionError(info)
                        alloc = info["alloc_peak"]
                    print("  dir length=%d place=%s runs=%s rounds=%s write=%s read=%s "
                          "peak=%s alloc=%s"
                          % (length, place, info["runs"], info["rounds"],
                             info["write_bytes"], info["read_bytes"],
                             info["peak"], alloc))

        def test_long_row_fits_in_memory():
            # 20 short rows plus one 1000-character field fit at 4096/128.
            # The long row at the start, middle, or end must stay in memory.
            sanitized = "sanitize" in FLAGS
            short = ("same", "small")
            long_row = ("same", "z" * 1000)
            for place in ("start", "middle", "end"):
                shorts = [short] * 20
                if place == "start":
                    rows = [long_row] + shorts
                elif place == "end":
                    rows = shorts + [long_row]
                else:
                    rows = shorts[:10] + [long_row] + shorts[10:]
                info = sort_tsv(small, rows, [0], alloc=True)
                if info["runs"] != "0" or info["write_bytes"] != "0" or info["read_bytes"] != "0":
                    raise AssertionError("expected in-memory sort: %s" % info)
                if sanitized:
                    alloc = "off"
                else:
                    alloc = info["alloc_peak"]
                print("  fit-1000 place=%s runs=%s peak=%s alloc=%s budget=%s"
                      % (place, info["runs"], info["peak"], alloc, info["budget"]))

        def test_tsv_multirow_runs():
            # Short rows that do not fit in 4096. Each initial run holds more
            # than one row. One size finishes in a single merge round; a
            # larger size needs more than one round.
            def rows(count):
                out = []
                for i in range(count):
                    out.append(("%05d" % ((i * 17) % 997), "v%05d" % i))
                return out
            one = sort_tsv(small, rows(80), [0], alloc=True)
            many = sort_tsv(small, rows(500), [0], alloc=True)
            for label, info, count in (("one-round", one, 80), ("multi-round", many, 500)):
                runs = int(info["runs"])
                if runs < 2 or runs * 2 > count:
                    raise AssertionError("initial runs are not multi-row: %s" % info)
                if int(info["write_bytes"]) <= 0 or int(info["read_bytes"]) <= 0:
                    raise AssertionError(info)
                print("  tsv-%s rows=%d runs=%s rounds=%s fan_in=%s peak=%s alloc=%s"
                      % (label, count, info["runs"], info["rounds"], info["fan_in"],
                         info["peak"], info.get("alloc_peak", "off")))
            if int(one["rounds"]) != 1:
                raise AssertionError(one)
            if int(many["rounds"]) < 2:
                raise AssertionError(many)

        def test_tsv_same_rows_two_budgets():
            rows = [("same", "row-%02d" % i) for i in range(80)]
            wide, wide_rows = execute_tsv(default, rows, [0])
            tight, tight_rows = execute_tsv(small, rows, [0], alloc=True)
            expect = sorted(rows, key=lambda row: tsv_key(row, [0]))
            if wide_rows != expect or tight_rows != wide_rows:
                raise AssertionError("budget changed the TSV result")
            if wide["runs"] != "0" or wide["write_bytes"] != "0" or wide["read_bytes"] != "0":
                raise AssertionError(wide)
            if int(tight["runs"]) < 2 or int(tight["write_bytes"]) <= 0:
                raise AssertionError(tight)
            if int(tight["runs"]) * 2 > len(rows):
                raise AssertionError("small budget spilled one row per run: %s" % tight)
            print("  tsv two-budget default runs=%s write=%s small runs=%s rounds=%s write=%s peak=%s"
                  % (wide["runs"], wide["write_bytes"], tight["runs"], tight["rounds"],
                     tight["write_bytes"], tight["peak"]))

        def test_variable_length_position():
            # Same rows, long field at the start, middle, or end. Python's
            # sort is stable, and every key is "same", so the expected order
            # is the input order. A case that fits stays in memory. A case
            # that does not fit spills runs that still hold more than one
            # row. alloc_peak counts the record the sort is holding.
            sanitized = "sanitize" in FLAGS
            for count in (25, 28, 29, 30, 31, 35):
                for length in (300, 600):
                    for place in ("start", "middle", "end"):
                        short = ("same", "small")
                        long_row = ("same", "z" * length)
                        if place == "start":
                            rows = [long_row] + [short] * count
                        elif place == "end":
                            rows = [short] * count + [long_row]
                        else:
                            head = count // 2
                            rows = [short] * head + [long_row] + [short] * (count - head)
                        info = sort_tsv(small, rows, [0], alloc=True)
                        if info["input"] != str(len(rows)) or info["output"] != str(len(rows)):
                            raise AssertionError(info)
                        runs = int(info["runs"])
                        if runs == 0:
                            if info["write_bytes"] != "0" or info["read_bytes"] != "0":
                                raise AssertionError(info)
                        elif runs >= len(rows) or int(info["write_bytes"]) <= 0:
                            raise AssertionError("unexpected spill shape: %s" % info)
                        if sanitized:
                            if info.get("alloc_tracked") != "0":
                                raise AssertionError(info)
                            alloc = "off"
                        else:
                            if info.get("alloc_tracked") != "1":
                                raise AssertionError("allocation tracking did not run: %s" % info)
                            alloc = info["alloc_peak"]
                        print("  variable shorts=%d length=%d place=%s runs=%s rounds=%s "
                              "peak=%s alloc=%s budget=%s"
                              % (count, length, place, info["runs"], info["rounds"],
                                 info["peak"], alloc, info["budget"]))
            folder = tempfile.mkdtemp(prefix="cs764-ext-")
            try:
                source = os.path.join(folder, "in.tsv")
                output = os.path.join(folder, "out.tsv")
                write_tsv(source, [("same", "z" * 5000)], "k\tv")
                proc = run(small, ["sort-tsv-alloc", source, output, "0"])
                if proc.returncode == 0 or "a record does not fit in MEMORY_SIZE" not in proc.stdout:
                    raise AssertionError(proc.stdout + proc.stderr)
                if "TEMPS 0" not in proc.stdout:
                    raise AssertionError(proc.stdout + proc.stderr)
                print("  variable oversized length=5000 error=record temps=0")
            finally:
                shutil.rmtree(folder, ignore_errors=True)

        def test_minimum_sets():
            folder = tempfile.mkdtemp(prefix="cs764-ext-")
            try:
                write_fixed(os.path.join(folder, "in.txt"), ["%08d" % i for i in range(8)])
                proc = run(tight, ["sort-fixed", os.path.join(folder, "in.txt"),
                                   os.path.join(folder, "out.txt"), "8", "8"])
                if proc.returncode == 0 or "MEMORY_SIZE" not in proc.stdout:
                    raise AssertionError(proc.stdout + proc.stderr)
                if "TEMPS" not in proc.stdout:
                    raise AssertionError(proc.stdout)
            finally:
                shutil.rmtree(folder, ignore_errors=True)

        case("external_no_spill", test_no_spill)
        case("external_one_merge_round", test_one_round)
        case("external_fixed_budget_grows", test_fixed_budget_grows)
        case("external_same_rows_under_two_budgets", test_same_result_under_two_budgets)
        case("external_empty_single_and_short_last_run", test_edges)
        case("external_tsv_nulls_lengths_and_compound_key", test_tsv_shapes)
        case("external_equal_keys_across_runs", test_stable_across_runs)
        case("external_official_shape_stays_in_memory", test_official_shape_stays_in_memory)
        case("external_writer_reservation_boundary", test_writer_reservation_boundary)
        case("external_directory_reservation_boundary", test_directory_reservation_boundary)
        case("external_long_row_fits_in_memory", test_long_row_fits_in_memory)
        case("external_tsv_multirow_runs", test_tsv_multirow_runs)
        case("external_tsv_same_rows_two_budgets", test_tsv_same_rows_two_budgets)
        case("external_variable_length_position", test_variable_length_position)
        case("external_repeat_interleave_and_early_cleanup", test_repeat_and_early)
        case("external_roundtrip_corrupt_write_and_oversize", test_format_and_errors)
        case("external_minimum_working_set_fails", test_minimum_sets)
    finally:
        shutil.rmtree(work, ignore_errors=True)

    print("summary cases=%d failed=%d" % (PASSED + FAILED, FAILED))
    return 1 if FAILED else 0


if __name__ == "__main__":
    sys.exit(main())
