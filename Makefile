CXX ?= g++
CXXFLAGS ?= -O2 -g
CXXFLAGS += -std=c++17 -Wall -Wextra -Wpedantic -Werror
CPPFLAGS += -Iinclude -Inative
HEADERS := $(wildcard include/wavefield/*.hpp native/*.hpp)
CORE := src/analyzer.cpp src/engine.cpp
TESTS := build/analyzer_test build/engine_test build/scenes_test

.PHONY: all check test
all: test
check: test
test: $(TESTS)
	@set -e; for task in $^; do ./$$task; done

build:
	mkdir -p $@

build/analyzer_test: tests/analyzer_test.cpp src/analyzer.cpp $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $(filter %.cpp,$^) -o $@

build/engine_test: tests/engine_test.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $(filter %.cpp,$^) -o $@

build/scenes_test: tests/scenes_test.cpp native/scenes.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $(filter %.cpp,$^) -o $@

.PHONY: sanitize
sanitize: $(addsuffix -san,$(TESTS))
	@set -e; for task in $^; do ./$$task; done

build/%_test-san: tests/%_test.cpp $(CORE) native/scenes.cpp $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -O1 -fno-omit-frame-pointer \
		-fsanitize=address,undefined $(filter %.cpp,$^) -o $@

WEB := web/index.html web/style.css web/app.js web/inter.woff2 web/Inter-OFL.txt
check: build/web_asset.hpp
build/web_asset.hpp: $(WEB) tools/embed.py | build
	python3 tools/embed.py $@
