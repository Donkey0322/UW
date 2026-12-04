CPPOPT=-g -Og -D_DEBUG
# -O2 -Os -Ofast
# -fprofile-generate -fprofile-use
CPPFLAGS=$(CPPOPT) -Wall -std=c++11 -pedantic -pthread -I.
# Sanitizer builds do not replace CPPFLAGS. -O1 is the usual setting for
# ASan/UBSan, and -fno-sanitize-recover=undefined is required so UndefinedBehaviorSanitizer
# exits non-zero. Apple's UBSan otherwise reports the error and returns 0.
# LeakSanitizer is not enabled: on this platform AddressSanitizer rejects detect_leaks.
SAN_FLAGS=-g -O1 -Wall -std=c++11 -pedantic -pthread -I. -fsanitize=address,undefined -fno-sanitize-recover=undefined -fno-omit-frame-pointer
# Probe by compiling a real "#include <cstdio>". printf octal \043 is '#',
# which keeps make from turning the line into a backslash-hash comment.
# The SDK -I fallback is added only when that probe fails and the header
# exists in the SDK. A toolchain that already finds <cstdio> adds nothing.
SDK_CXX_INC := $(shell xcrun --show-sdk-path 2>/dev/null)/usr/include/c++/v1
CXX_HEADER_OK := $(shell printf '\043include <cstdio>\n' | $(CXX) -fsyntax-only -x c++ - >/dev/null 2>&1 && echo yes)
ifneq ($(CXX_HEADER_OK),yes)
  ifneq ($(wildcard $(SDK_CXX_INC)/cstdio),)
    CPPFLAGS += -I$(SDK_CXX_INC)
    SAN_FLAGS += -I$(SDK_CXX_INC)
  endif
endif
# -Wparentheses -Wno-unused-parameter -Wformat-security
# -fno-rtti -std=c++11 -std=c++98

# documents and scripts
DOCS=Tasks.txt
SCRS=

# headers and code sources
HDRS=	defs.h Record.h MemHierarchy.h \
		Iterator.h Scan.h Sort.h Write.h \
		Witness.h InStream.h MergeJoin.h HashJoin.h Aggregate.h Filter.h RunStore.h Ovc.h StorageTiers.h StorageTierOptions.h
SRCS=	defs.cpp Assert.cpp Record.cpp Test.cpp \
		Iterator.cpp Scan.cpp Sort.cpp Write.cpp \
		Witness.cpp InStream.cpp MergeJoin.cpp HashJoin.cpp Aggregate.cpp \
		RunStore.cpp Filter.cpp IteratorTest.cpp

# compilation targets
OBJS=	defs.o Assert.o Record.o Test.o \
		Iterator.o Scan.o Sort.o Write.o \
		Witness.o InStream.o MergeJoin.o HashJoin.o Aggregate.o \
		RunStore.o Filter.o

# RCS assists
REV=-q -f
MSG=no message

# default target
#
Test.exe : Makefile $(OBJS)
	g++ $(CPPFLAGS) -o Test.exe $(OBJS)

IteratorTest.exe : Makefile IteratorTest.o defs.o Assert.o Record.o Iterator.o Scan.o Sort.o Write.o Witness.o RunStore.o InStream.o Aggregate.o MergeJoin.o HashJoin.o Filter.o
	g++ $(CPPFLAGS) -o IteratorTest.exe IteratorTest.o defs.o Assert.o Record.o Iterator.o Scan.o Sort.o Write.o Witness.o RunStore.o InStream.o Aggregate.o MergeJoin.o HashJoin.o Filter.o

QUERY_SRCS=queries/QueryMain.cpp queries/QueryBuild.cpp \
		queries/q01.cpp queries/q02.cpp queries/q03.cpp \
		queries/q04.cpp queries/q05.cpp queries/q06.cpp
QUERY_ENGINE=defs.cpp Assert.cpp Record.cpp Iterator.cpp Scan.cpp Sort.cpp \
		Write.cpp Witness.cpp InStream.cpp MergeJoin.cpp HashJoin.cpp Aggregate.cpp \
		RunStore.cpp Filter.cpp
QUERY_BIN=./Query.exe
QUERY_HDRS=queries/QueryPlans.h
SPILL128=build/query-m4096-p128/Query.exe
SPILL800=build/query-m4096-p800/Query.exe
QUERY_TEST_ARGS=--query-bin="$(CURDIR)/Query.exe" \
		--spill128="$(CURDIR)/$(SPILL128)" --spill800="$(CURDIR)/$(SPILL800)"

.PHONY : test test-regression test-public test-public-sanitizer \
	test-sanitizer test-sanitizer-regression clean queries \
	query1 query2 query3 query4 query5 query6 test-queries \
	test-adaptive test-cache-runs test-read-ahead test-ovc test-storage-tiers bench-storage-tiers demo-storage-tiers test-hash-join bench-hash-join bench-ovc bench-adaptive bench-cache-runs bench-read-ahead

# Official tests run from the vendored suite. Flags already include the SDK
# probe above. Plain and sanitizer keep separate work directories.
PUBLIC_RUNNER = python3 "$(CURDIR)/tools/run_public_tests.py" \
	--adapter "$(CURDIR)/tests/adapters" --engine "$(CURDIR)" --cxx "g++" --make "$(MAKE)"

Query.exe : Makefile $(QUERY_SRCS) $(QUERY_ENGINE) $(HDRS) $(QUERY_HDRS) PlanTypes.h
	g++ $(CPPFLAGS) -o Query.exe $(QUERY_SRCS) $(QUERY_ENGINE)

build/query-m4096-p128/MemHierarchy.h : MemHierarchy.h
	mkdir -p build/query-m4096-p128
	sed -e 's/^#define MEMORY_SIZE.*/#define MEMORY_SIZE     4096UL/' \
		-e 's/^#define HDD_PAGE_SIZE.*/#define HDD_PAGE_SIZE   128UL/' \
		MemHierarchy.h > build/query-m4096-p128/MemHierarchy.h

build/query-m4096-p800/MemHierarchy.h : MemHierarchy.h
	mkdir -p build/query-m4096-p800
	sed -e 's/^#define MEMORY_SIZE.*/#define MEMORY_SIZE     4096UL/' \
		-e 's/^#define HDD_PAGE_SIZE.*/#define HDD_PAGE_SIZE   800UL/' \
		MemHierarchy.h > build/query-m4096-p800/MemHierarchy.h

$(SPILL128) : Makefile build/query-m4096-p128/MemHierarchy.h $(QUERY_SRCS) $(QUERY_ENGINE) $(HDRS) $(QUERY_HDRS) PlanTypes.h
	g++ -Ibuild/query-m4096-p128 $(CPPFLAGS) -o $(SPILL128) $(QUERY_SRCS) $(QUERY_ENGINE)

$(SPILL800) : Makefile build/query-m4096-p800/MemHierarchy.h $(QUERY_SRCS) $(QUERY_ENGINE) $(HDRS) $(QUERY_HDRS) PlanTypes.h
	g++ -Ibuild/query-m4096-p800 $(CPPFLAGS) -o $(SPILL800) $(QUERY_SRCS) $(QUERY_ENGINE)

queries : Query.exe

query1 : Query.exe
	mkdir -p queries/out
	./Query.exe --query 1 --students queries/data/students.tsv --enrollment queries/data/enrollment.tsv --output queries/out/q01.tsv

query2 : Query.exe
	mkdir -p queries/out
	./Query.exe --query 2 --students queries/data/students.tsv --enrollment queries/data/enrollment.tsv --output queries/out/q02.tsv

query3 : Query.exe
	mkdir -p queries/out
	./Query.exe --query 3 --students queries/data/students.tsv --enrollment queries/data/enrollment.tsv --output queries/out/q03.tsv

query4 : Query.exe
	mkdir -p queries/out
	./Query.exe --query 4 --students queries/data/students.tsv --enrollment queries/data/enrollment.tsv --courses queries/data/courses.tsv --output queries/out/q04.tsv

query5 : Query.exe
	mkdir -p queries/out
	./Query.exe --query 5 --values queries/data/values.tsv --output queries/out/q05.tsv

query6 : Query.exe
	mkdir -p queries/out
	./Query.exe --query 6 --values queries/data/values.tsv --output queries/out/q06.tsv

test-queries : Query.exe $(SPILL128) $(SPILL800)
	status=0; \
	python3 tests/test_query01.py $(QUERY_TEST_ARGS) || status=$$?; \
	python3 tests/test_query02.py $(QUERY_TEST_ARGS) || status=$$?; \
	python3 tests/test_query03.py $(QUERY_TEST_ARGS) || status=$$?; \
	python3 tests/test_query04.py $(QUERY_TEST_ARGS) || status=$$?; \
	python3 tests/test_query05.py $(QUERY_TEST_ARGS) || status=$$?; \
	python3 tests/test_query06.py $(QUERY_TEST_ARGS) || status=$$?; \
	exit $$status

test-adaptive : Test.exe
	python3 tests/test_cli_plan_alloc.py --flags="$(CPPFLAGS)"
	python3 tests/test_adaptive_sort.py --flags="$(CPPFLAGS)" --test="$(CURDIR)/Test.exe"

test-storage-tiers : Test.exe
	python3 tests/test_storage_tiers.py --flags="$(CPPFLAGS)" --test="$(CURDIR)/Test.exe"

bench-storage-tiers :
	python3 bench/bench_storage_tiers.py --flags="$(CPPFLAGS)"

demo-storage-tiers :
	python3 bench/bench_storage_tiers.py --flags="$(CPPFLAGS)" --demo

test-hash-join :
	python3 tests/test_hash_join.py --flags="$(CPPFLAGS)"

bench-hash-join :
	python3 bench/bench_hash_join.py --flags="$(CPPFLAGS)"

test-ovc : Test.exe
	python3 tests/test_offset_value_coding.py --flags="$(CPPFLAGS)" --test="$(CURDIR)/Test.exe"

bench-ovc :
	python3 bench/bench_ovc.py --flags="$(CPPFLAGS)"

test-read-ahead : Test.exe
	python3 tests/test_read_ahead.py --flags="$(CPPFLAGS)" --test="$(CURDIR)/Test.exe"

bench-read-ahead :
	python3 bench/bench_read_ahead.py --flags="$(CPPFLAGS)"

test-cache-runs : Test.exe
	python3 tests/test_cache_runs.py --flags="$(CPPFLAGS)" --test="$(CURDIR)/Test.exe"

bench-adaptive :
	python3 bench/bench_adaptive.py --flags="$(CPPFLAGS)"

bench-cache-runs :
	python3 bench/bench_cache_runs.py --flags="$(CPPFLAGS)"

test-regression : Test.exe IteratorTest.exe Query.exe $(SPILL128) $(SPILL800)
	status=0; \
	./IteratorTest.exe || status=$$?; \
	python3 tests/test_public_runner.py || status=$$?; \
	python3 tests/test_in_memory_sort.py "$(CURDIR)/Test.exe" || status=$$?; \
	python3 tests/test_adaptive_sort.py --flags="$(CPPFLAGS)" --test="$(CURDIR)/Test.exe" || status=$$?; \
	python3 tests/test_cli_plan_alloc.py --flags="$(CPPFLAGS)" || status=$$?; \
	python3 tests/test_offset_value_coding.py --flags="$(CPPFLAGS)" --test="$(CURDIR)/Test.exe" || status=$$?; \
	python3 tests/test_read_ahead.py --flags="$(CPPFLAGS)" --test="$(CURDIR)/Test.exe" || status=$$?; \
	python3 tests/test_cache_runs.py --flags="$(CPPFLAGS)" --test="$(CURDIR)/Test.exe" || status=$$?; \
	python3 tests/test_tsv_sort.py "$(CURDIR)/Test.exe" || status=$$?; \
	python3 tests/test_external_sort.py --flags="$(CPPFLAGS)" || status=$$?; \
	python3 tests/test_graceful.py --flags="$(CPPFLAGS)" || status=$$?; \
	python3 tests/test_peek_bound.py --flags="$(CPPFLAGS)" || status=$$?; \
	python3 tests/test_join_forecast.py --flags="$(CPPFLAGS)" || status=$$?; \
	python3 tests/test_alloc_owner.py --flags="$(CPPFLAGS)" || status=$$?; \
	python3 tests/test_collect_parse.py || status=$$?; \
	python3 tests/test_distinct.py --flags="$(CPPFLAGS)" || status=$$?; \
	python3 tests/test_count.py --flags="$(CPPFLAGS)" || status=$$?; \
	python3 tests/test_storage_tiers.py --flags="$(CPPFLAGS)" --test="$(CURDIR)/Test.exe" || status=$$?; \
	python3 tests/test_hash_join.py --flags="$(CPPFLAGS)" || status=$$?; \
	python3 tests/test_inner_join.py --flags="$(CPPFLAGS)" || status=$$?; \
	python3 tests/test_outer_join.py --flags="$(CPPFLAGS)" || status=$$?; \
	python3 tests/test_semi_anti_join.py --flags="$(CPPFLAGS)" || status=$$?; \
	python3 tests/test_set_operations.py --flags="$(CPPFLAGS)" || status=$$?; \
	python3 tests/test_filter.py --flags="$(CPPFLAGS)" || status=$$?; \
	python3 tests/test_query01.py $(QUERY_TEST_ARGS) || status=$$?; \
	python3 tests/test_query02.py $(QUERY_TEST_ARGS) || status=$$?; \
	python3 tests/test_query03.py $(QUERY_TEST_ARGS) || status=$$?; \
	python3 tests/test_query04.py $(QUERY_TEST_ARGS) || status=$$?; \
	python3 tests/test_query05.py $(QUERY_TEST_ARGS) || status=$$?; \
	python3 tests/test_query06.py $(QUERY_TEST_ARGS) || status=$$?; \
	exit $$status

# One recipe, so -j cannot overlap this suite with the regression suite.
test : test-regression
	$(PUBLIC_RUNNER) --flags "$(CPPFLAGS)" --work "$(CURDIR)/build/public-tests/plain"

test-public :
	$(PUBLIC_RUNNER) --flags "$(CPPFLAGS)" --work "$(CURDIR)/build/public-tests/plain" $(if $(TESTS),--tests $(TESTS),)

test-public-sanitizer :
	$(PUBLIC_RUNNER) --flags "$(SAN_FLAGS)" --work "$(CURDIR)/build/public-tests/sanitizer" $(if $(TESTS),--tests $(TESTS),)

test-sanitizer-regression :
	mkdir -p build/san
	echo 'int main(){return 0;}' | g++ -fsanitize=address -x c++ - -o build/san/leak-probe
	ASAN_OPTIONS=detect_leaks=1 ./build/san/leak-probe > build/san/leak-probe.out 2>&1; \
	probe_status=$$?; \
	cat build/san/leak-probe.out; \
	if grep -q "detect_leaks is not supported" build/san/leak-probe.out; then \
		echo "sanitizer: LeakSanitizer is not supported on this platform. Leak detection is not treated as passed."; \
	elif [ $$probe_status -eq 0 ]; then \
		echo "sanitizer: detect_leaks probe exited 0. This probe is an empty program and does not certify the project."; \
	else \
		echo "sanitizer: unexpected leak-detection probe status $$probe_status"; \
		exit 1; \
	fi
	g++ $(SAN_FLAGS) -o build/san/Test.exe \
		defs.cpp Assert.cpp Record.cpp Test.cpp Iterator.cpp Scan.cpp Sort.cpp Write.cpp \
		Witness.cpp InStream.cpp MergeJoin.cpp HashJoin.cpp Aggregate.cpp RunStore.cpp Filter.cpp
	g++ $(SAN_FLAGS) -o build/san/IteratorTest.exe \
		defs.cpp Assert.cpp Record.cpp Iterator.cpp Scan.cpp Sort.cpp Write.cpp Witness.cpp RunStore.cpp InStream.cpp Aggregate.cpp MergeJoin.cpp HashJoin.cpp Filter.cpp IteratorTest.cpp
	g++ $(SAN_FLAGS) -o build/san/Query.exe $(QUERY_SRCS) $(QUERY_ENGINE)
	mkdir -p build/san/p128 build/san/p800
	sed -e 's/^#define MEMORY_SIZE.*/#define MEMORY_SIZE     4096UL/' \
		-e 's/^#define HDD_PAGE_SIZE.*/#define HDD_PAGE_SIZE   128UL/' \
		MemHierarchy.h > build/san/p128/MemHierarchy.h
	sed -e 's/^#define MEMORY_SIZE.*/#define MEMORY_SIZE     4096UL/' \
		-e 's/^#define HDD_PAGE_SIZE.*/#define HDD_PAGE_SIZE   800UL/' \
		MemHierarchy.h > build/san/p800/MemHierarchy.h
	g++ -Ibuild/san/p128 $(SAN_FLAGS) -o build/san/Query-p128.exe $(QUERY_SRCS) $(QUERY_ENGINE)
	g++ -Ibuild/san/p800 $(SAN_FLAGS) -o build/san/Query-p800.exe $(QUERY_SRCS) $(QUERY_ENGINE)
	status=0; \
	./build/san/IteratorTest.exe || status=$$?; \
	python3 tests/test_public_runner.py || status=$$?; \
	python3 tests/test_in_memory_sort.py "$(CURDIR)/build/san/Test.exe" || status=$$?; \
	python3 tests/test_adaptive_sort.py --flags="$(SAN_FLAGS)" --test="$(CURDIR)/build/san/Test.exe" || status=$$?; \
	python3 tests/test_cli_plan_alloc.py --flags="$(SAN_FLAGS)" || status=$$?; \
	python3 tests/test_offset_value_coding.py --flags="$(SAN_FLAGS)" --test="$(CURDIR)/build/san/Test.exe" || status=$$?; \
	python3 tests/test_read_ahead.py --flags="$(SAN_FLAGS)" --test="$(CURDIR)/build/san/Test.exe" || status=$$?; \
	python3 tests/test_cache_runs.py --flags="$(SAN_FLAGS)" --test="$(CURDIR)/build/san/Test.exe" || status=$$?; \
	python3 tests/test_tsv_sort.py "$(CURDIR)/build/san/Test.exe" || status=$$?; \
	python3 tests/test_external_sort.py --flags="$(SAN_FLAGS)" || status=$$?; \
	python3 tests/test_graceful.py --flags="$(SAN_FLAGS)" || status=$$?; \
	python3 tests/test_peek_bound.py --flags="$(SAN_FLAGS)" || status=$$?; \
	python3 tests/test_join_forecast.py --flags="$(SAN_FLAGS)" || status=$$?; \
	python3 tests/test_alloc_owner.py --flags="$(SAN_FLAGS)" || status=$$?; \
	python3 tests/test_collect_parse.py || status=$$?; \
	python3 tests/test_distinct.py --flags="$(SAN_FLAGS)" || status=$$?; \
	python3 tests/test_count.py --flags="$(SAN_FLAGS)" || status=$$?; \
	python3 tests/test_storage_tiers.py --flags="$(SAN_FLAGS)" --test="$(CURDIR)/build/san/Test.exe" || status=$$?; \
	python3 tests/test_hash_join.py --flags="$(SAN_FLAGS)" || status=$$?; \
	python3 tests/test_inner_join.py --flags="$(SAN_FLAGS)" || status=$$?; \
	python3 tests/test_outer_join.py --flags="$(SAN_FLAGS)" || status=$$?; \
	python3 tests/test_semi_anti_join.py --flags="$(SAN_FLAGS)" || status=$$?; \
	python3 tests/test_set_operations.py --flags="$(SAN_FLAGS)" || status=$$?; \
	python3 tests/test_filter.py --flags="$(SAN_FLAGS)" || status=$$?; \
	python3 tests/test_query01.py --sanitizer --query-bin="$(CURDIR)/build/san/Query.exe" --spill128="$(CURDIR)/build/san/Query-p128.exe" --spill800="$(CURDIR)/build/san/Query-p800.exe" || status=$$?; \
	python3 tests/test_query02.py --sanitizer --query-bin="$(CURDIR)/build/san/Query.exe" --spill128="$(CURDIR)/build/san/Query-p128.exe" --spill800="$(CURDIR)/build/san/Query-p800.exe" || status=$$?; \
	python3 tests/test_query03.py --sanitizer --query-bin="$(CURDIR)/build/san/Query.exe" --spill128="$(CURDIR)/build/san/Query-p128.exe" --spill800="$(CURDIR)/build/san/Query-p800.exe" || status=$$?; \
	python3 tests/test_query04.py --sanitizer --query-bin="$(CURDIR)/build/san/Query.exe" --spill128="$(CURDIR)/build/san/Query-p128.exe" --spill800="$(CURDIR)/build/san/Query-p800.exe" || status=$$?; \
	python3 tests/test_query05.py --sanitizer --query-bin="$(CURDIR)/build/san/Query.exe" --spill128="$(CURDIR)/build/san/Query-p128.exe" --spill800="$(CURDIR)/build/san/Query-p800.exe" || status=$$?; \
	python3 tests/test_query06.py --sanitizer --query-bin="$(CURDIR)/build/san/Query.exe" --spill128="$(CURDIR)/build/san/Query-p128.exe" --spill800="$(CURDIR)/build/san/Query-p800.exe" || status=$$?; \
	exit $$status

test-sanitizer : test-sanitizer-regression
	$(PUBLIC_RUNNER) --flags "$(SAN_FLAGS)" --work "$(CURDIR)/build/public-tests/sanitizer"

trace : Test.exe Makefile
	@date > trace
	./Test.exe >> trace
	@size -t Test.exe $(OBJS) | sort -r >> trace

$(OBJS) IteratorTest.o : Ovc.h

$(OBJS) : Makefile defs.h
Record.o : Record.h
Test.o : Iterator.h Scan.h Sort.h Write.h StorageTierOptions.h
IteratorTest.o : Makefile defs.h Record.h Iterator.h Scan.h Sort.h Write.h Witness.h InStream.h MergeJoin.h HashJoin.h
Iterator.o Scan.o Sort.o Write.o : Iterator.h Record.h
Witness.o InStream.o MergeJoin.o HashJoin.o Aggregate.o Filter.o : Iterator.h Record.h
Aggregate.o : Aggregate.h Record.h Witness.h
Scan.o : Scan.h
Sort.o : Sort.h Ovc.h MemHierarchy.h RunStore.h StorageTiers.h
RunStore.o : RunStore.h Record.h MemHierarchy.h
Write.o : Write.h
Witness.o : Witness.h
InStream.o : InStream.h
MergeJoin.o : MergeJoin.h
HashJoin.o : HashJoin.h MemHierarchy.h Witness.h
Filter.o : Filter.h Witness.h PlanTypes.h

list : Makefile
	echo Makefile $(HDRS) $(SRCS) $(DOCS) $(SCRS) > list
count : list
	@wc `cat list`

ci :
	ci $(REV) -m"$(MSG)" $(HDRS) $(SRCS) $(DOCS) $(SCRS)
	ci -l $(REV) -m"$(MSG)" Makefile
co :
	co $(REV) -l $(HDRS) $(SRCS) $(DOCS) $(SCRS)

# Products only. tests/public, queries/data, and bench CSVs are not products.
clean :
	@rm -f $(OBJS) IteratorTest.o Test.exe IteratorTest.exe Query.exe Test.exe.stackdump trace output.txt
	@rm -rf build queries/out
