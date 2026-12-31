CXX ?= g++
CXXFLAGS ?= -std=c++17 -Wall -Wextra -O1 -fsanitize=address,undefined
SRC := ../../src/query_utils.cpp ../../src/remote_auth.cpp ../../src/remote_signing_key.cpp ../../src/packet_dedup.cpp ../../src/rxt_protocol.cpp

test: exchange_test commands_test
	./exchange_test
	./commands_test

exchange_test: exchange_test.cpp ../../include/config_file_store.h ../../include/recent_answers.h ../../include/reply_pause.h
	$(CXX) $(CXXFLAGS) -I../../include -o $@ exchange_test.cpp

commands_test: commands_test.cpp $(SRC) $(wildcard ../../include/*.h) $(wildcard stubs/*.h stubs/*/*.h)
	$(CXX) $(CXXFLAGS) -Wno-sign-compare -Wno-maybe-uninitialized -DENABLE_RF_OTA -Istubs -I../../include -I../../tools/lora_ota/include -o $@ commands_test.cpp $(SRC) -lcrypto

clean:
	rm -f exchange_test commands_test

.PHONY: test clean
