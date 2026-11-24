#!/usr/bin/env python3
"""COUNT(*) and COUNT(column) checked against a full-row Python oracle.

The oracle groups by the whole key tuple. A matching sum of counts is not
enough: every group's key and count are compared.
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
    "InStream.cpp",
    "Aggregate.cpp",
    "MergeJoin.cpp",
    "Filter.cpp",
    "RunStore.cpp",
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
        return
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
    cmd = ["g++"]
    if memory is not None:
        header = os.path.join(directory, "override")
        write_header(header, memory, page)
        cmd.append("-I" + header)
    cmd.append("-I" + SRC)
    if FLAGS:
        cmd.extend(FLAGS.split())
    cmd.extend(["-o", binary])
    cmd.extend(os.path.join(SRC, name) for name in SOURCES)
    proc = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE, universal_newlines=True)
    if proc.returncode != 0:
        raise AssertionError(proc.stderr)
    return binary


def run(binary, args, env=None):
    return subprocess.run(
        [binary] + args,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        universal_newlines=True,
        timeout=120,
        env=env,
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


def write_tsv(path, rows, header):
    with open(path, "w", encoding="ascii", newline="\n") as handle:
        handle.write(header + "\n")
        for row in rows:
            cells = []
            for cell in row:
                cells.append("\\N" if cell is None else cell)
            handle.write("\t".join(cells) + "\n")


def read_tsv(path):
    with open(path, "r", encoding="ascii", newline="\n") as handle:
        return [line.rstrip("\n").split("\t") for line in handle if line.rstrip("\n")]


def order_key(cells):
    return tuple((0, "") if cell is None else (1, cell) for cell in cells)


def oracle(rows, keys, counted):
    groups = []
    index = {}
    for row in rows:
        key = tuple(row[key] for key in keys)
        if key not in index:
            index[key] = len(groups)
            groups.append([key, 0])
        if counted is None or row[counted] is not None:
            groups[index[key]][1] += 1
    groups.sort(key=lambda item: order_key(item[0]))
    def cell(value):
        return "\\N" if value is None else value
    return [[cell(value) for value in key] + [str(count)] for key, count in groups]


def execute(binary, mode, rows, keys, counted, header, env=None):
    work = tempfile.mkdtemp(prefix="cs764-count-")
    try:
        source = os.path.join(work, "in.tsv")
        output = os.path.join(work, "out.tsv")
        write_tsv(source, rows, header)
        counted_arg = "*" if counted is None else str(counted)
        proc = run(binary, [mode, source, output, ",".join(str(key) for key in keys), counted_arg], env)
        if proc.returncode != 0:
            raise AssertionError(proc.stdout + proc.stderr)
        info = fields(result_line(proc.stdout))
        if int(info["peak"]) > int(info["budget"]):
            raise AssertionError("peak exceeds budget: %s" % info)
        if int(info["temps"]) != 0:
            raise AssertionError("temporary directories left: %s" % info)
        if info.get("alloc_tracked") == "1" and int(info["alloc_peak"]) > int(info["budget"]):
            raise AssertionError("alloc peak exceeds budget: %s" % info)
        got = read_tsv(output)
        expect = oracle(rows, keys, counted)
        if got != expect:
            raise AssertionError("mismatch\n%s\n%s" % (got, expect))
        if info["input"] != str(len(rows)) or info["output"] != str(len(expect)):
            raise AssertionError(info)
        return info
    finally:
        shutil.rmtree(work, ignore_errors=True)


def show(label, info):
    alloc = info.get("alloc_peak", "off")
    if info.get("alloc_tracked") != "1":
        alloc = "off"
    print("  %s input=%s output=%s runs=%s rounds=%s peak=%s alloc=%s"
          % (label, info["input"], info["output"], info["runs"], info["rounds"],
             info["peak"], alloc))


def main():
    work = tempfile.mkdtemp(prefix="cs764-count-build-")
    try:
        default = compile_driver(os.path.join(work, "default"))
        small = compile_driver(os.path.join(work, "small"), 4096, 128)
        wide = compile_driver(os.path.join(work, "wide"), 4096, 800)
        mem16_page128 = compile_driver(os.path.join(work, "m16-p128"), 16384, 128)
        mem16_page800 = compile_driver(os.path.join(work, "m16-p800"), 16384, 800)

        def test_shapes():
            header = "a\tb\tc"
            shapes = [
                ("empty", [], [0], None),
                ("single", [("a", "1", "z")], [0], None),
                ("one-group", [("a", "1", "z"), ("a", "2", "y"), ("a", None, "z")], [0], None),
                ("all-different", [("a", "1", "z"), ("b", "1", "y"), ("c", "1", "x")], [0], None),
                ("column", [("a", "1", "z"), ("a", "1", "y"), ("a", None, "z"), ("b", None, "z")], [0], 1),
                ("null-key", [(None, "1", "z"), (None, None, "y"), ("a", "1", "z")], [0], None),
                ("compound", [("a", "1", "z"), ("a", "1", "y"), ("a", "2", "z")], [0, 1], None),
                ("reordered", [("a", "1", "m"), ("b", "1", "m"), ("a", "2", "q")], [2, 0], None),
                ("count-other", [("a", "1", "z"), ("a", None, "y"), ("b", "2", "z")], [0], 2),
                ("text", [("01", "x", "z"), ("1", "x", "z"), ("01", "x", "y")], [0, 1], None),
            ]
            for name, rows, keys, counted in shapes:
                for mode in ("sort-count", "instream-count"):
                    info = execute(default, mode, rows, keys, counted, header)
                    if info.get("verified") != "1":
                        raise AssertionError(info)
                    print("  shape %s %s input=%s output=%s" % (
                        name, mode, info["input"], info["output"]))

        def test_scales():
            header = "a\tb"
            memory_rows = [("g%02d" % (i % 7), "v") for i in range(20)]
            info = execute(default, "sort-count-alloc", memory_rows, [0], None, header)
            if info["runs"] != "0" or info["rounds"] != "0":
                raise AssertionError(info)
            show("in-memory", info)
            other = execute(default, "instream-count", memory_rows, [0], None, header)
            if other["output"] != info["output"]:
                raise AssertionError(other)

            rows = [("k%03d" % i, "v") for i in range(70)]
            rows.insert(35, rows[0])
            rows.append(rows[1])
            rows.append(rows[-2])
            info = execute(small, "sort-count-alloc", rows, [0, 1], None, header)
            if int(info["runs"]) < 2 or int(info["rounds"]) != 1:
                raise AssertionError("expected one merge round: %s" % info)
            show("one-round", info)
            streamed = execute(small, "instream-count", rows, [0, 1], None, header)
            if streamed["output"] != info["output"]:
                raise AssertionError(streamed)

            many = [("k%03d" % i, "v") for i in range(80)]
            many.insert(40, many[0])
            many.append(many[1])
            many.append(many[-2])
            info = execute(wide, "sort-count-alloc", many, [0, 1], None, header)
            if int(info["rounds"]) < 2 or int(info["runs"]) <= int(info["fan_in_limit"]):
                raise AssertionError("expected multiple merge rounds: %s" % info)
            show("multi-round", info)

            for width in (200, 400, 600):
                long_row = [("a" * width, "b" * width)]
                info = execute(small, "sort-count-alloc", long_row, [0, 1], None, header)
                if int(info["peak"]) > 4096 or int(info["alloc_peak"]) > 4096:
                    raise AssertionError(info)
                print("  long n=%d peak=%s alloc=%s" % (width, info["peak"], info["alloc_peak"]))

        def test_group_switch():
            # Each row is its own group: column 2 is constant, column 1 is not.
            # 25 is the in-memory boundary that used to fail while switching
            # groups. 26 spills. Both page sizes have to finish all three.
            header = "a\tb\tc"
            for page_name, binary in (("page128", small), ("page800", wide)):
                for count in (24, 25, 26):
                    rows = [("unused", "v%02d" % i, "same") for i in range(count)]
                    witnessed = execute(binary, "sort-count", rows, [2, 1], None, header)
                    if witnessed.get("verified") != "1":
                        raise AssertionError(witnessed)
                    info = execute(binary, "sort-count-alloc", rows, [2, 1], None, header)
                    show("%s rows=%d" % (page_name, count), info)
            pair = [("a" * 600, "z" * 600), ("b" * 600, "z" * 600)]
            for page_name, binary in (("page128", small), ("page800", wide)):
                witnessed = execute(binary, "sort-count", pair, [0, 1], None, "a\tb")
                if witnessed.get("verified") != "1":
                    raise AssertionError(witnessed)
                info = execute(binary, "sort-count-alloc", pair, [0, 1], None, "a\tb")
                show("%s two-by-600" % page_name, info)

        def test_capacity_boundary():
            # Exact final width stays inside 4096. A push_back that doubles the
            # field vector overlaps the old buffer and crosses 4096.
            header_parts = {
                3: ("a\tb\tc", (600, 600, 616)),
                4: ("a\tb\tc\td", (450, 450, 450, 450)),
                5: ("a\tb\tc\td\te", (350, 350, 350, 350, 350)),
                8: ("a\tb\tc\td\te\tf\tg\th", (200,) * 8),
            }
            for columns, (header, lengths) in header_parts.items():
                row = tuple("x" * length for length in lengths)
                keys = list(range(columns))
                info = execute(small, "sort-count-alloc", [row], keys, None, header)
                if int(info["peak"]) > 4096 or int(info["alloc_peak"]) > 4096:
                    raise AssertionError("columns=%d %s" % (columns, info))
                if info["output"] != "1":
                    raise AssertionError(info)
                print("  capacity columns=%d peak=%s alloc=%s" % (
                    columns, info["peak"], info["alloc_peak"]))

        def test_resident_budget():
            # Each row is its own group. The first count of each width fits
            # the aggregation and stays in memory. The next count fits the
            # sort but not the aggregation, so it spills while the previous
            # batch can still be written. One more row spills because of the
            # sort itself. A partial key is smaller than the raw row and
            # stays when the all-key batch cannot.
            def col_header(columns):
                return "\t".join("c%d" % index for index in range(columns))

            def make_rows(columns, count, unique_at):
                rows = []
                for index in range(count):
                    cells = ["same"] * columns
                    cells[unique_at] = "v%02d" % index
                    rows.append(tuple(cells))
                return rows

            def check(binary, label, columns, count, keys, counted, stay):
                body = make_rows(columns, count, keys[0])
                witnessed = execute(binary, "sort-count", body, keys, counted,
                                    col_header(columns))
                if witnessed.get("verified") != "1":
                    raise AssertionError("%s witness %s" % (label, witnessed))
                info = execute(binary, "sort-count-alloc", body, keys, counted,
                               col_header(columns))
                if int(info["peak"]) > 4096 or int(info["alloc_peak"]) > 4096:
                    raise AssertionError("%s budget %s" % (label, info))
                runs = int(info["runs"])
                if stay is True and (runs != 0 or int(info["rounds"]) != 0):
                    raise AssertionError("%s expected no spill %s" % (label, info))
                if stay is False and runs < 1:
                    raise AssertionError("%s expected a spill %s" % (label, info))
                show(label, info)

            widths = (
                (6, (15, 16, 17)),
                (8, (11, 12, 13)),
                (12, (8, 9, 10)),
            )
            for columns, counts in widths:
                keys = list(range(columns))
                for count in counts:
                    label = "page128 %dcol n=%d star" % (columns, count)
                    check(small, label, columns, count, keys, None, count == counts[0])
            # Page 800 still finishes the six-column boundary. Eight-column
            # rows that have to spill do not: two page-sized readers plus the
            # COUNT handoff exceed 4096, so that page is not a success case.
            for count in (15, 16, 17):
                label = "page800 6col n=%d star" % count
                check(wide, label, 6, count, list(range(6)), None, count == 15)
            check(wide, "page800 8col n=11 star", 8, 11, list(range(8)), None, True)
            for columns, counts in widths:
                keys = list(range(columns))
                counted = columns - 1
                for count in counts:
                    label = "page128 %dcol n=%d count(%d)" % (columns, count, counted)
                    check(small, label, columns, count, keys, counted, count == counts[0])

            check(small, "page128 6col keys=5,0 n=16 star", 6, 16, [5, 0], None, True)
            check(small, "page128 8col keys=7,1 n=12 count(3)", 8, 12, [7, 1], 3, True)
            check(small, "page128 12col keys=11 n=9 star", 12, 9, [11], None, True)
            check(wide, "page800 6col keys=5,0 n=16 star", 6, 16, [5, 0], None, True)

            header = col_header(6)
            mixed = []
            for index in range(8):
                counted_value = None if index % 2 == 0 else "v"
                mixed.append((
                    "same", "k%d" % (index % 3), "same", "g%d" % (index % 3),
                    counted_value, "tail"))
            witnessed = execute(small, "sort-count", mixed, [3, 1], 4, header)
            if witnessed.get("verified") != "1":
                raise AssertionError(witnessed)
            info = execute(small, "sort-count-alloc", mixed, [3, 1], 4, header)
            if int(info["peak"]) > 4096 or int(info["alloc_peak"]) > 4096:
                raise AssertionError(info)
            if int(info["runs"]) != 0:
                raise AssertionError("partial nulls spilled %s" % info)
            show("page128 6col keys=3,1 nulls count(4)", info)

        def test_partial_long():
            def expect_memory(binary, label, rows, keys, counted, header, peak):
                witnessed = execute(binary, "sort-count", rows, keys, counted, header)
                if witnessed.get("verified") != "1":
                    raise AssertionError("%s witness %s" % (label, witnessed))
                info = execute(binary, "sort-count-alloc", rows, keys, counted, header)
                if int(info["runs"]) != 0 or int(info["rounds"]) != 0:
                    raise AssertionError("%s spilled %s" % (label, info))
                if int(info["peak"]) != peak:
                    raise AssertionError("%s peak %s" % (label, info))
                if info.get("alloc_tracked") == "1" and int(info["alloc_peak"]) != peak:
                    raise AssertionError("%s alloc %s" % (label, info))
                show(label, info)

            def expect_refuse(binary, label, rows, keys, header):
                work_dir = tempfile.mkdtemp(prefix="cs764-count-")
                try:
                    source = os.path.join(work_dir, "in.tsv")
                    output = os.path.join(work_dir, "out.tsv")
                    write_tsv(source, rows, header)
                    proc = run(binary, [
                        "sort-count-alloc", source, output,
                        ",".join(str(key) for key in keys), "*"])
                finally:
                    shutil.rmtree(work_dir, ignore_errors=True)
                text = proc.stdout + proc.stderr
                if proc.returncode == 0 or "does not fit" not in text:
                    raise AssertionError("%s accepted\n%s" % (label, text))
                if "TEMPS 0" not in proc.stdout:
                    raise AssertionError("%s temps\n%s" % (label, text))
                print("  %s refused" % label)

            nonkey = [("k%d" % i, "z" * 300, "z" * 300, "z" * 300) for i in range(3)]
            header4 = "a\tb\tc\td"
            one = [("k0", "z" * 2000)]
            header2 = "a\tb"
            for page, binary in (("page128", small), ("page800", wide)):
                expect_memory(binary, "%s 4col n=3 keys=0" % page,
                              nonkey, [0], None, header4, 3376)
                expect_memory(binary, "%s 2col n=1 keys=0" % page,
                              one, [0], None, header2, 2208)
                expect_refuse(binary, "%s 2col n=1 keys=1" % page,
                              one, [1], header2)
                expect_memory(binary, "%s 600 in key" % page,
                              [("z" * 600, "k")], [0], None, header2, 1416)
                expect_memory(binary, "%s 600 nonkey" % page,
                              [("z" * 600, "k")], [1], None, header2, 808)

            counted_rows = [
                ("k0", None, "g", "z" * 300),
                ("k1", "v", "g", "z" * 300),
                ("k0", None, "h", "z" * 300),
            ]
            for page, binary in (("page128", small), ("page800", wide)):
                witnessed = execute(binary, "sort-count", counted_rows, [2, 0], 1, header4)
                if witnessed.get("verified") != "1":
                    raise AssertionError(witnessed)
                info = execute(binary, "sort-count-alloc", counted_rows, [2, 0], 1, header4)
                if info["runs"] != "0" or info["output"] != "3":
                    raise AssertionError(info)
                if int(info["peak"]) > 4096 or int(info["alloc_peak"]) > 4096:
                    raise AssertionError(info)
                show("%s keys=2,0 count(1)" % page, info)

        def test_load_linear():
            calls = {}
            for count in (128, 256, 512):
                rows = [("same",)] * count
                info = execute(default, "sort-count-alloc", rows, [0], None, "a")
                if info["runs"] != "0" or info["output"] != "1":
                    raise AssertionError(info)
                calls[count] = int(info["load_calls"])
                print("  load n=%d calls=%d peak=%s" % (
                    count, calls[count], info["peak"]))
            if calls[256] >= calls[128] * 3 or calls[512] >= calls[256] * 3:
                raise AssertionError("load calls still superlinear %s" % calls)
            if calls[512] >= calls[128] * 8 or calls[512] >= 100000:
                raise AssertionError("load calls too high %s" % calls)
            rows = [("same",)] * 100000
            witnessed = execute(default, "sort-count", rows, [0], None, "a")
            if witnessed.get("verified") != "1" or witnessed["output"] != "1":
                raise AssertionError(witnessed)
            if witnessed["runs"] != "0":
                raise AssertionError(witnessed)
            info = execute(default, "sort-count-alloc", rows, [0], None, "a")
            if info["output"] != "1" or info["runs"] != "0" or info["input"] != "100000":
                raise AssertionError(info)
            if int(info["peak"]) > int(info["budget"]) or int(info["alloc_peak"]) > int(info["budget"]):
                raise AssertionError(info)
            show("100000", info)

        def test_wide_missing_heaps():
            def expect_memory(binary, label, rows, keys, counted, header, peak, env=None):
                witnessed = execute(binary, "sort-count", rows, keys, counted, header, env)
                if witnessed.get("verified") != "1":
                    raise AssertionError("%s witness %s" % (label, witnessed))
                info = execute(binary, "sort-count-alloc", rows, keys, counted, header, env)
                if info["runs"] != "0" or info["rounds"] != "0":
                    raise AssertionError("%s spilled %s" % (label, info))
                if int(info["peak"]) != peak:
                    raise AssertionError("%s peak %s" % (label, info))
                if info.get("alloc_tracked") == "1" and int(info["alloc_peak"]) != peak:
                    raise AssertionError("%s alloc %s" % (label, info))
                if int(info["peak"]) > int(info["budget"]):
                    raise AssertionError(info)
                show(label, info)

            def expect_refuse(binary, label, rows, keys, header, env=None):
                work_dir = tempfile.mkdtemp(prefix="cs764-count-")
                try:
                    source = os.path.join(work_dir, "in.tsv")
                    output = os.path.join(work_dir, "out.tsv")
                    write_tsv(source, rows, header)
                    proc = run(binary, [
                        "sort-count-alloc", source, output,
                        ",".join(str(key) for key in keys), "*"], env)
                finally:
                    shutil.rmtree(work_dir, ignore_errors=True)
                text = proc.stdout + proc.stderr
                if proc.returncode == 0 or "does not fit" not in text:
                    raise AssertionError("%s accepted\n%s" % (label, text))
                if "TEMPS 0" not in proc.stdout:
                    raise AssertionError("%s temps\n%s" % (label, text))
                print("  %s refused" % label)

            def wide_row(columns, last):
                return ("k0",) + ("s",) * (columns - 2) + (last,)

            def header_for(columns):
                return "\t".join("c%d" % i for i in range(columns))

            long_key = "z" * 8000
            for page, binary in (("page128", mem16_page128), ("page800", mem16_page800)):
                row129 = wide_row(129, long_key)
                expect_memory(binary, "%s 129col keys=0" % page,
                              [row129], [0], None, header_for(129), 12272)
                expect_memory(binary, "%s 128col keys=0" % page,
                              [wide_row(128, long_key)], [0], None, header_for(128), 12240)
                expect_refuse(binary, "%s 129col keys=128" % page,
                              [row129], [128], header_for(129))
                expect_memory(binary, "%s 129col 600 nonkey" % page,
                              [wide_row(129, "z" * 600)], [0], None, header_for(129), 4872)
                expect_memory(binary, "%s 129col 600 key" % page,
                              [wide_row(129, "z" * 600)], [128], None, header_for(129), 5480)
                null_row = ("k0", None, "g") + ("s",) * 125 + (long_key,)
                expect_memory(binary, "%s 129col keys=2,0 count(1)" % page,
                              [null_row], [2, 0], 1, header_for(129), 12304)
                expect_memory(binary, "%s 129col count(128)" % page,
                              [row129], [0], 128, header_for(129), 12272)

            hidden = os.environ.copy()
            hidden["CS764_NO_COLUMN_HEAPS"] = "1"
            hidden_rows = [("k%d" % i, "z" * 300, "z" * 300, "z" * 300) for i in range(3)]
            header4 = "a\tb\tc\td"
            for page, binary in (("page128", small), ("page800", wide)):
                expect_memory(binary, "%s noheap keys=0" % page,
                              hidden_rows, [0], None, header4, 3376, hidden)
                expect_memory(binary, "%s noheap count(1)" % page,
                              hidden_rows, [0], 1, header4, 3376, hidden)
                expect_memory(binary, "%s noheap 600 key" % page,
                              [("z" * 600, "k")], [0], None, "a\tb", 1416, hidden)
                expect_memory(binary, "%s noheap 600 nonkey" % page,
                              [("z" * 600, "k")], [1], None, "a\tb", 808, hidden)
                expect_refuse(binary, "%s noheap 2000 key" % page,
                              [("k0", "z" * 2000)], [1], "a\tb", hidden)

            held = [("z" * 100, "s", "s")]
            held += [("k%02d" % i, "s", "s") for i in range(21)]
            held += [("end", "z" * 200, "s")]
            header3 = "a\tb\tc"
            hinted = execute(small, "sort-count", held, [0], None, header3)
            if hinted.get("verified") != "1":
                raise AssertionError(hinted)
            hinted_alloc = execute(small, "sort-count-alloc", held, [0], None, header3)
            if hinted_alloc["runs"] != "2" or hinted_alloc["rounds"] != "1" or hinted_alloc["peak"] != "3752":
                raise AssertionError(hinted_alloc)
            if hinted_alloc.get("alloc_tracked") == "1" and hinted_alloc["alloc_peak"] != "3752":
                raise AssertionError(hinted_alloc)
            show("page128 hinted held", hinted_alloc)
            hidden_seen = execute(small, "sort-count", held, [0], None, header3, hidden)
            if hidden_seen.get("verified") != "1" or hidden_seen["output"] != "23":
                raise AssertionError(hidden_seen)
            hidden_alloc = execute(small, "sort-count-alloc", held, [0], None, header3, hidden)
            if hidden_alloc["output"] != "23" or hidden_alloc["runs"] != "2" or hidden_alloc["peak"] != "3752":
                raise AssertionError(hidden_alloc)
            if hidden_alloc.get("alloc_tracked") == "1" and hidden_alloc["alloc_peak"] != "3752":
                raise AssertionError(hidden_alloc)
            show("page128 noheap held", hidden_alloc)

        case("count_shapes", test_shapes)
        case("count_memory_one_round_and_multi_round", test_scales)
        case("count_group_switch_boundary", test_group_switch)
        case("count_output_capacity_boundary", test_capacity_boundary)
        case("count_resident_budget", test_resident_budget)
        case("count_partial_long_nonkey", test_partial_long)
        case("count_load_linear", test_load_linear)
        case("count_wide_missing_heaps", test_wide_missing_heaps)
    finally:
        shutil.rmtree(work, ignore_errors=True)

    print("summary cases=%d failed=%d" % (PASSED + FAILED, FAILED))
    return 1 if FAILED else 0


if __name__ == "__main__":
    sys.exit(main())
