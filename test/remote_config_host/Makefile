CXX ?= g++
CXXFLAGS ?= -std=c++17 -Wall -Wextra -O1

remote_config_test: remote_config_test.cpp ../../src/remote_config.cpp ../../include/remote_config.h stubs/Arduino.h
	$(CXX) $(CXXFLAGS) -Istubs -I../../include -o $@ remote_config_test.cpp ../../src/remote_config.cpp

test: remote_config_test
	./remote_config_test

clean:
	rm -f remote_config_test

.PHONY: test clean
