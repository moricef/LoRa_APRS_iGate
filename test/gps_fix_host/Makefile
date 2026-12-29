CXX ?= g++
CXXFLAGS ?= -std=c++17 -Wall -Wextra -Werror -I../../include

.PHONY: all test clean

all: gps_fix_test

gps_fix_test: gps_fix_test.cpp ../../include/gps_fix.h
	$(CXX) $(CXXFLAGS) $< -o $@

test: gps_fix_test
	./gps_fix_test

clean:
	rm -f gps_fix_test
