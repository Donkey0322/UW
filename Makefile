CPPOPT=-g -Og -D_DEBUG
# -O2 -Os -Ofast
# -fprofile-generate -fprofile-use
CPPFLAGS=$(CPPOPT) -Wall -ansi -pedantic
# -Wparentheses -Wno-unused-parameter -Wformat-security
# -fno-rtti -std=c++11 -std=c++98

# documents and scripts
DOCS=Tasks.txt
SCRS=

# headers and code sources
HDRS=	defs.h Record.h MemHierarchy.h \
		Iterator.h Scan.h Sort.h Write.h \
		Witness.h InStream.h MergeJoin.h
SRCS=	defs.cpp Assert.cpp Record.cpp Test.cpp \
		Iterator.cpp Scan.cpp Sort.cpp Write.cpp \
		Witness.cpp InStream.cpp MergeJoin.cpp

# compilation targets
OBJS=	defs.o Assert.o Record.o Test.o \
		Iterator.o Scan.o Sort.o Write.o \
		Witness.o InStream.o MergeJoin.o

# RCS assists
REV=-q -f
MSG=no message

# default target
#
Test.exe : Makefile $(OBJS)
	g++ $(CPPFLAGS) -o Test.exe $(OBJS)

test : Test.exe
	./Test.exe

trace : Test.exe Makefile
	@date > trace
	./Test.exe >> trace
	@size -t Test.exe $(OBJS) | sort -r >> trace

$(OBJS) : Makefile defs.h
Record.o : Record.h
Test.o : Iterator.h Scan.h Sort.h Write.h
Iterator.o Scan.o Sort.o Write.o : Iterator.h Record.h
Witness.o InStream.o MergeJoin.o : Iterator.h Record.h
Scan.o : Scan.h
Sort.o : Sort.h MemHierarchy.h
Write.o : Write.h
Witness.o : Witness.h
InStream.o : InStream.h
MergeJoin.o : MergeJoin.h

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
	@rm -f $(OBJS) Test.exe Test.exe.stackdump trace output.txt
