CPPOPT=-g -Og -D_DEBUG
# -O2 -Os -Ofast
# -fprofile-generate -fprofile-use
CPPFLAGS=$(CPPOPT) -Wall -std=c++11 -pedantic -I.
# Sanitizer builds do not replace CPPFLAGS. -O1 is the usual setting for
# ASan/UBSan, and -fno-sanitize-recover=undefined is required so UndefinedBehaviorSanitizer
# exits non-zero. Apple's UBSan otherwise reports the error and returns 0.
# LeakSanitizer is not enabled: on this platform AddressSanitizer rejects detect_leaks.
SAN_FLAGS=-g -O1 -Wall -std=c++11 -pedantic -I. -fsanitize=address,undefined -fno-sanitize-recover=undefined -fno-omit-frame-pointer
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
		Witness.h InStream.h MergeJoin.h Aggregate.h Filter.h
SRCS=	defs.cpp Assert.cpp Record.cpp Test.cpp \
		Iterator.cpp Scan.cpp Sort.cpp Write.cpp \
		Witness.cpp InStream.cpp MergeJoin.cpp Aggregate.cpp \
		RunStore.cpp Filter.cpp IteratorTest.cpp

# compilation targets
OBJS=	defs.o Assert.o Record.o Test.o \
		Iterator.o Scan.o Sort.o Write.o \
		Witness.o InStream.o MergeJoin.o Aggregate.o \
		RunStore.o Filter.o

# RCS assists
REV=-q -f
MSG=no message

# default target
#
Test.exe : Makefile $(OBJS)
	g++ $(CPPFLAGS) -o Test.exe $(OBJS)

IteratorTest.exe : Makefile IteratorTest.o defs.o Assert.o Record.o Iterator.o Scan.o Sort.o Write.o Witness.o RunStore.o InStream.o Aggregate.o MergeJoin.o Filter.o
	g++ $(CPPFLAGS) -o IteratorTest.exe IteratorTest.o defs.o Assert.o Record.o Iterator.o Scan.o Sort.o Write.o Witness.o RunStore.o InStream.o Aggregate.o MergeJoin.o Filter.o

.PHONY : test test-sanitizer clean

test : Test.exe IteratorTest.exe
	status=0; \
	./IteratorTest.exe || status=$$?; \
	python3 tests/test_in_memory_sort.py "$(CURDIR)/Test.exe" || status=$$?; \
	python3 tests/test_tsv_sort.py "$(CURDIR)/Test.exe" || status=$$?; \
	python3 tests/test_external_sort.py --flags="$(CPPFLAGS)" || status=$$?; \
	python3 tests/test_distinct.py --flags="$(CPPFLAGS)" || status=$$?; \
	python3 tests/test_count.py --flags="$(CPPFLAGS)" || status=$$?; \
	python3 tests/test_inner_join.py --flags="$(CPPFLAGS)" || status=$$?; \
	python3 tests/test_outer_join.py --flags="$(CPPFLAGS)" || status=$$?; \
	python3 tests/test_semi_anti_join.py --flags="$(CPPFLAGS)" || status=$$?; \
	python3 tests/test_set_operations.py --flags="$(CPPFLAGS)" || status=$$?; \
	python3 tests/test_filter.py --flags="$(CPPFLAGS)" || status=$$?; \
	exit $$status

test-sanitizer :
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
		Witness.cpp InStream.cpp MergeJoin.cpp Aggregate.cpp RunStore.cpp Filter.cpp
	g++ $(SAN_FLAGS) -o build/san/IteratorTest.exe \
		defs.cpp Assert.cpp Record.cpp Iterator.cpp Scan.cpp Sort.cpp Write.cpp Witness.cpp RunStore.cpp InStream.cpp Aggregate.cpp MergeJoin.cpp Filter.cpp IteratorTest.cpp
	status=0; \
	./build/san/IteratorTest.exe || status=$$?; \
	python3 tests/test_in_memory_sort.py "$(CURDIR)/build/san/Test.exe" || status=$$?; \
	python3 tests/test_tsv_sort.py "$(CURDIR)/build/san/Test.exe" || status=$$?; \
	python3 tests/test_external_sort.py --flags="$(SAN_FLAGS)" || status=$$?; \
	python3 tests/test_distinct.py --flags="$(SAN_FLAGS)" || status=$$?; \
	python3 tests/test_count.py --flags="$(SAN_FLAGS)" || status=$$?; \
	python3 tests/test_inner_join.py --flags="$(SAN_FLAGS)" || status=$$?; \
	python3 tests/test_outer_join.py --flags="$(SAN_FLAGS)" || status=$$?; \
	python3 tests/test_semi_anti_join.py --flags="$(SAN_FLAGS)" || status=$$?; \
	python3 tests/test_set_operations.py --flags="$(SAN_FLAGS)" || status=$$?; \
	python3 tests/test_filter.py --flags="$(SAN_FLAGS)" || status=$$?; \
	exit $$status

trace : Test.exe Makefile
	@date > trace
	./Test.exe >> trace
	@size -t Test.exe $(OBJS) | sort -r >> trace

$(OBJS) : Makefile defs.h
Record.o : Record.h
Test.o : Iterator.h Scan.h Sort.h Write.h
IteratorTest.o : Makefile defs.h Record.h Iterator.h Scan.h Sort.h Write.h Witness.h InStream.h MergeJoin.h
Iterator.o Scan.o Sort.o Write.o : Iterator.h Record.h
Witness.o InStream.o MergeJoin.o Aggregate.o Filter.o : Iterator.h Record.h
Aggregate.o : Aggregate.h Record.h Witness.h
Scan.o : Scan.h
Sort.o : Sort.h MemHierarchy.h RunStore.h
RunStore.o : RunStore.h Record.h MemHierarchy.h
Write.o : Write.h
Witness.o : Witness.h
InStream.o : InStream.h
MergeJoin.o : MergeJoin.h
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

clean :
	@rm -f $(OBJS) IteratorTest.o Test.exe IteratorTest.exe Test.exe.stackdump trace output.txt
	@rm -rf build
