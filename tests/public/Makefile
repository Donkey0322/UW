# CS764 public tests.
#
#   make test                    build the tests against your engine, run them all
#   make test TESTS="t05 t11"    run only some tests (name prefixes)
#   make clean                   remove the build and the results (without ENGINE: every build)
#
# Each file of tests/ is built into its own program, from your engine's
# sources; make runs them, prints the total, and ends with "Error 1" when a
# test did not pass.

# ---- your engine: edit these here, or give them on the command line --------------

# the folder of your sources (all its .cpp files except those with a main ())
ENGINE       ?=
# other sources to leave out, e.g. one that does not compile yet: HashJoin.cpp
EXCLUDE      ?=
# compiler flags (C++11 or newer: the tests need it), and link flags (e.g. -pthread)
ENGINE_FLAGS ?= -std=c++11
ENGINE_LIBS  ?=
# the folder of EnginePlans.h, which maps the tests' plans onto your classes
ADAPTER      ?= adapter

# ---------------------------------------------------------------------------------------

KIT   := $(abspath .)
TESTS ?=

.PHONY : test clean
# keep the object files, so that an unchanged test is not built again
.SECONDARY :

# ---- building ------------------------------------------------------------------

ifneq ($(MAKECMDGOALS),clean)
ifeq ($(strip $(ENGINE)),)
$(error set ENGINE to your engine's folder: at the top of the Makefile, or make test ENGINE=../my_engine)
endif
ifeq ($(wildcard $(ENGINE)/*.cpp),)
$(error ENGINE=$(ENGINE): no such folder, or no .cpp files in it (paths must not contain spaces))
endif
endif

CXX            ?= g++
ADAPTER_DIR    := $(abspath $(ADAPTER))
ENGINE_DIR     := $(abspath $(ENGINE))
ENGINE_NAME    := $(notdir $(ENGINE_DIR))
HAS_MAIN       := ^[[:space:]]*int[[:space:]]+main[[:space:]]*[(]
ENGINE_SOURCES := $(filter-out $(addprefix $(ENGINE_DIR)/,$(EXCLUDE)), \
	$(shell grep -L -E '$(HAS_MAIN)' $(ENGINE_DIR)/*.cpp 2> /dev/null))
BUILD          := $(KIT)/build/$(ENGINE_NAME)
CXXFLAGS       := -g -O1 -MMD -MP $(ENGINE_FLAGS) -I$(ADAPTER_DIR) -I$(ENGINE_DIR) -I$(KIT)
# one program per test
PROGRAMS    := $(patsubst $(KIT)/tests/%.cpp,$(BUILD)/%.exe,$(wildcard $(KIT)/tests/*.cpp))
KIT_SOURCES := $(KIT)/TestPlans.cpp $(KIT)/RunTests.cpp
# the adapter is EnginePlans.h; any .cpp files next to it are built too
ADAPTER_SOURCES := $(wildcard $(ADAPTER_DIR)/*.cpp)
# what every program links: the kit, the adapter and the engine
OBJECTS  := $(patsubst %.cpp,$(BUILD)/kit/%.o,$(notdir $(KIT_SOURCES))) \
	$(patsubst %.cpp,$(BUILD)/adapter/%.o,$(notdir $(ADAPTER_SOURCES))) \
	$(patsubst %.cpp,$(BUILD)/engine/%.o,$(notdir $(ENGINE_SOURCES)))
# what the objects were built with, kept in build/<engine>/settings: when it
# changes (another adapter, other flags), everything is rebuilt
SETTINGS := $(CXX) $(CXXFLAGS) $(ENGINE_LIBS) | $(EXCLUDE)
DEPENDS  := $(KIT)/Makefile $(BUILD)/settings
ifneq ($(MAKECMDGOALS),clean)
$(shell mkdir -p $(BUILD); echo '$(SETTINGS)' | cmp -s - $(BUILD)/settings || echo '$(SETTINGS)' > $(BUILD)/settings)
endif

vpath %.cpp $(sort $(dir $(KIT_SOURCES) $(ENGINE_SOURCES) $(ADAPTER_SOURCES)))

$(BUILD)/%.exe : $(BUILD)/suite/%.o $(OBJECTS)
	@echo "  link $(notdir $@)"
	@$(CXX) $(CXXFLAGS) -o $@ $^ $(ENGINE_LIBS)

$(BUILD)/suite/%.o : $(KIT)/tests/%.cpp $(DEPENDS)
	@mkdir -p $(dir $@)
	@echo "  compile tests/$(notdir $<)"
	@$(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD)/kit/%.o : %.cpp $(DEPENDS)
	@mkdir -p $(dir $@)
	@echo "  compile $(notdir $<)"
	@$(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD)/adapter/%.o : %.cpp $(DEPENDS)
	@mkdir -p $(dir $@)
	@echo "  compile $(notdir $<)"
	@$(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD)/engine/%.o : %.cpp $(DEPENDS)
	@mkdir -p $(dir $@)
	@echo "  compile $(notdir $<)"
	@$(CXX) $(CXXFLAGS) -c $< -o $@

-include $(wildcard $(BUILD)/*/*.d)

# ---- running ------------------------------------------------------------------

# each test is its own program: run those whose names start with TESTS
# (all by default), then print the total
test : $(PROGRAMS)
	@printf "CS764 tests, engine: %s, MEMORY_SIZE from its MemHierarchy.h\n" $(ENGINE_NAME)
	@for t in $(TESTS); do ls $(BUILD)/$$t*.exe > /dev/null 2>&1 || echo "no test matches \"$$t\""; done
	@for p in $(PROGRAMS); do n=$$(basename $$p .exe); ok=$(if $(TESTS),0,1); \
		for t in $(TESTS); do case $$n in $$t*) ok=1;; esac; done; \
		[ $$ok = 1 ] && $$p; done | tee $(BUILD)/last-run.txt
	@awk '/^PASS/ { p++ } /^(PASS|FAIL|UNSP)/ { n++ } /^UNSP/ { u++ } \
		END { if (n == 0) { print "no test matches TESTS=\"$(TESTS)\""; exit 1 } \
		printf "%d of %d tests passed", p, n; if (u) printf ", %d unsupported", u; print ""; exit (p != n) }' \
		$(BUILD)/last-run.txt

clean :
	rm -rf build/$(ENGINE_NAME) out
	@rmdir build 2>/dev/null || true
