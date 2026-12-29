CXX ?= g++
CXXFLAGS ?= -std=c++17 -Wall -Wextra -Werror -I../../include

.PHONY: all test clean

all: freq_cal_test

freq_cal_test: freq_cal_test.cpp ../../include/freq_cal_math.h
	$(CXX) $(CXXFLAGS) $< -o $@

test: freq_cal_test
	./freq_cal_test

clean:
	rm -f freq_cal_test
