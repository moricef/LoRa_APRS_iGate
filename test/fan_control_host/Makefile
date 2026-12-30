CXX ?= g++
CXXFLAGS ?= -std=c++17 -Wall -Wextra -Werror -I../../include

.PHONY: all test clean

all: fan_control_test

fan_control_test: fan_control_test.cpp ../../include/fan_control.h
	$(CXX) $(CXXFLAGS) $< -o $@

test: fan_control_test
	./fan_control_test

clean:
	rm -f fan_control_test
