CXX ?= c++
CXXFLAGS ?= -std=c++17 -O2 -Wall -Wextra -Wpedantic
PYTHON ?= python3
CPPFLAGS += -I. -Iinclude
CORE = $(wildcard src/*.cpp)
HEADERS = $(wildcard *.h include/*.h)
.PHONY: all test clean
all: search_engine
search_engine: main.cpp $(CORE) $(HEADERS)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $(filter %.cpp,$^) $(LDFLAGS) -pthread -o $@
build/%: tests/%.cpp $(CORE) $(HEADERS)
	mkdir -p build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -UNDEBUG $(filter %.cpp,$^) $(LDFLAGS) -pthread -o $@
test: search_engine build/unit_tests build/advanced build/concurrent
	./build/unit_tests
	./build/advanced
	./build/concurrent
	$(PYTHON) tests/test_cli.py ./search_engine
clean:
	rm -rf build
	rm -f search_engine
