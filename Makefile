CXX      ?= g++
CXXFLAGS ?= -std=c++17 -O2 -Wall -Wextra -Wpedantic
CPPFLAGS += -Iinclude

LIB_SRC := src/LogEntry.cpp src/LogParser.cpp src/LogDatabase.cpp src/Filter.cpp \
           src/Analyzer.cpp src/Profiler.cpp src/Cli.cpp
LIB_OBJ := $(LIB_SRC:src/%.cpp=build/%.o)

all: bin/loganalyzer bin/loggen

bin/loganalyzer: $(LIB_OBJ) build/main.o | bin
	$(CXX) $(CXXFLAGS) $^ -o $@

bin/loggen: tools/log_generator.cpp build/LogEntry.o | bin
	$(CXX) $(CXXFLAGS) $(CPPFLAGS) $^ -o $@

bin/tests: tests/test_basic.cpp $(LIB_OBJ) | bin
	$(CXX) $(CXXFLAGS) $(CPPFLAGS) $< $(LIB_OBJ) -o $@

build/%.o: src/%.cpp | build
	$(CXX) $(CXXFLAGS) $(CPPFLAGS) -c $< -o $@

build bin:
	mkdir -p $@

test: bin/tests
	./bin/tests

clean:
	rm -rf build bin

.PHONY: all test clean
