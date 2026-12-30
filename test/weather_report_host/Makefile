CXX ?= g++
CXXFLAGS ?= -std=c++17 -Wall -Wextra -Werror -I../../include

.PHONY: test
test:
	$(CXX) $(CXXFLAGS) weather_report_test.cpp -o /tmp/igate-weather-report-test
	/tmp/igate-weather-report-test
