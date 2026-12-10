CXX ?= g++
CXXFLAGS ?= -std=c++17 -Wall -Wextra -Werror -I../../include

.PHONY: test clean

return_route_test: return_route_test.cpp ../../src/aprs_return_route.cpp ../../src/packet_dedup.cpp ../../src/rxt_protocol.cpp ../../include/aprs_return_route.h ../../include/packet_dedup.h
	$(CXX) $(CXXFLAGS) $(filter %.cpp,$^) -o $@

station_integration_test: station_integration_test.cpp ../../src/station_utils.cpp ../../include/station_utils.h ../../src/aprs_return_route.cpp ../../src/packet_dedup.cpp ../../src/rxt_protocol.cpp ../../include/aprs_return_route.h stubs/Arduino.h ../digi-host/stubs/Arduino.h
	$(CXX) $(CXXFLAGS) -Wno-sign-compare -Istubs station_integration_test.cpp ../../src/aprs_return_route.cpp ../../src/packet_dedup.cpp ../../src/rxt_protocol.cpp -o $@

test: return_route_test station_integration_test
	./return_route_test
	./station_integration_test

clean:
	rm -f return_route_test station_integration_test
