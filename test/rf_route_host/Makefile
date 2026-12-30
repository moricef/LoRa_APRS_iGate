CXX ?= g++
ROOT := ../..
FLAGS := -std=c++17 -O1 -Wall -Wextra -Wno-unused-function -Wno-unused-parameter -Wno-unused-variable -fsanitize=address,undefined -fno-sanitize-recover=all \
	-DENABLE_RF_ROUTE -DENABLE_RF_OTA -DBOARD_ID=0x54474732 -Istubs -I. -I$(ROOT)/tools/lora_ota/include -I$(ROOT)/include
STATIONS := R1 R2 T
MODULES := RF_ROUTE RF_OTA LoRa_Utils Config Preferences

test: route_test
	./route_test

station_%.o: station.cpp stations.h $(ROOT)/src/rf_route.cpp $(ROOT)/include/rf_route.h $(wildcard $(ROOT)/tools/lora_ota/include/*.h) $(wildcard stubs/*.h)
	$(CXX) $(FLAGS) -DSTATION=$* $(foreach m,$(MODULES),-D$(m)=$(m)_$*) -c $< -o $@

route_test: route_test.cpp $(STATIONS:%=station_%.o)
	$(CXX) $(FLAGS) $^ -lcrypto -o $@

clean:
	rm -f route_test station_*.o
.PHONY: test clean
