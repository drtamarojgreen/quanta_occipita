CXX      = g++
CXXFLAGS = -std=c++17 -Wall -Wextra -O2
TARGET   = quanta_occipita
SRC      = src/main.cpp
COMPONENTS = src/components/validator.hpp src/components/git_manager.hpp src/components/generators.hpp src/components/skeletons.hpp src/components/manager.hpp src/components/sdd_builder.hpp

all: $(TARGET)

$(TARGET): $(SRC) src/cli.hpp src/bootstrapper.hpp src/console.hpp src/licenses.hpp $(COMPONENTS)
	$(CXX) $(CXXFLAGS) -o $(TARGET) $(SRC)

test: test_cli test_validator test_sdd_builder test_structural
	./test_cli
	./test_validator
	./test_sdd_builder
	./test_structural

test_cli: test/unit/test_cli.cpp src/cli.hpp
	$(CXX) $(CXXFLAGS) -Isrc -o test_cli test/unit/test_cli.cpp

test_validator: test/unit/test_validator.cpp src/components/validator.hpp
	$(CXX) $(CXXFLAGS) -Isrc -o test_validator test/unit/test_validator.cpp

test_sdd_builder: test/unit/test_sdd_builder.cpp src/components/sdd_builder.hpp src/cli.hpp
	$(CXX) $(CXXFLAGS) -Isrc -o test_sdd_builder test/unit/test_sdd_builder.cpp

test_structural: test/sdd/test_structural.cpp src/components/generators.hpp
	$(CXX) $(CXXFLAGS) -Isrc -o test_structural test/sdd/test_structural.cpp

SDD_SRC = test/sdd/sdd_runner.cpp test/sdd/fact_utils.cpp test/sdd/cards/StructuralCards.cpp

sdd_tests: $(SDD_SRC) test/sdd/sdd.h test/sdd/fact_utils.h
	$(CXX) $(CXXFLAGS) -Itest/sdd $(SDD_SRC) -o run_sdd_tests
	test/sdd/selftest/run_selftest.sh ./run_sdd_tests
	./run_sdd_tests --repo . test/sdd/facts/structure.facts test/sdd/facts/boundaries.facts

clean:
	rm -f $(TARGET) test_cli test_validator test_sdd_builder test_structural run_sdd_tests

install: $(TARGET)
	cp $(TARGET) /usr/local/bin/

.PHONY: all clean install test sdd_tests
