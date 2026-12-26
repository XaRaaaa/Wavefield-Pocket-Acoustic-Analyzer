CXX ?= g++
CXXFLAGS ?= -O2 -g
CXXFLAGS += -std=c++17 -Wall -Wextra -Wpedantic -Werror
CPPFLAGS += -Iinclude
HEADERS := $(wildcard include/wavefield/*.hpp)
TESTS := build/analyzer_test

.PHONY: all check test
all: test
check: test
test: $(TESTS)
	@set -e; for task in $^; do ./$$task; done

build:
	mkdir -p $@

build/analyzer_test: tests/analyzer_test.cpp src/analyzer.cpp $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $(filter %.cpp,$^) -o $@
