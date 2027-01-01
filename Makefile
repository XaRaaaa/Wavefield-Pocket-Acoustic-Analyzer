CXX ?= g++
CXXFLAGS ?= -O2 -g
CXXFLAGS += -std=c++17 -Wall -Wextra -Wpedantic -Werror
CPPFLAGS += -Iinclude -Inative -Ibuild
HEADERS := $(wildcard include/wavefield/*.hpp native/*.hpp)
CORE := src/analyzer.cpp src/engine.cpp
TESTS := build/analyzer_test build/engine_test build/scenes_test

.PHONY: all check test
all: build/wavefield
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
build/web_asset.hpp: $(WEB) tools/embed.py | build
	python3 tools/embed.py $@

SERVER := $(CORE) src/api.cpp native/main.cpp native/scenes.cpp
build/wavefield: $(SERVER) $(HEADERS) build/web_asset.hpp | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -pthread $(SERVER) -o $@

.PHONY: demo browser
demo: build/wavefield
	./build/wavefield
check: build/wavefield
	python3 tests/http_test.py ./build/wavefield
browser: build/wavefield
	python3 tests/browser_test.py ./build/wavefield
