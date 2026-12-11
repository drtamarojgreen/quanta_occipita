CXX ?= g++
CXXFLAGS ?= -std=c++17 -Wall -Wextra -O2
SDD_SRC = sdd_runner.cpp fact_utils.cpp cards/StructuralCards.cpp
RUNNER = run_sdd_tests
REPO_ROOT ?= ../..

all: sdd_tests

$(RUNNER): $(SDD_SRC) sdd.h fact_utils.h
	$(CXX) $(CXXFLAGS) -I. $(SDD_SRC) -o $(RUNNER)

sdd_tests: $(RUNNER)
	selftest/run_selftest.sh ./$(RUNNER)
	./$(RUNNER) --repo $(REPO_ROOT) facts/structure.facts facts/boundaries.facts

clean:
	rm -f $(RUNNER) $(RUNNER).exe

.PHONY: all sdd_tests clean
