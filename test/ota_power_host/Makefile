CXX ?= g++
CXXFLAGS ?= -std=c++17 -Wall -Wextra -Werror -I../../include

.PHONY: all test clean

all: ota_power_test

ota_power_test: ota_power_test.cpp ../../include/ota_power.h
	$(CXX) $(CXXFLAGS) $< -o $@

test: ota_power_test
	./ota_power_test

clean:
	rm -f ota_power_test
