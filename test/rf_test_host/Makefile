CXX ?= g++
CXXFLAGS ?= -std=c++17 -Wall -Wextra -Werror -I../../include

.PHONY: test clean
test: rf_test_test
	./rf_test_test

rf_test_test: rf_test_test.cpp ../../include/rf_test_engine.h ../../include/lora_frame_type.h
	$(CXX) $(CXXFLAGS) $< -o $@

clean:
	rm -f rf_test_test
