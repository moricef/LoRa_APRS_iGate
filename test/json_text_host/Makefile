# ArduinoJson comes from any PlatformIO build of this checkout.
ARDUINOJSON ?= $(firstword $(wildcard ../../.pio/libdeps/*/ArduinoJson/src))
CXXFLAGS = -std=c++17 -Wall -Wextra -Werror -fsanitize=address,undefined -I../../include -isystem $(ARDUINOJSON)

.PHONY: test
test:
	@d=$$(mktemp -d); trap 'rm -rf "$$d"' EXIT; \
	$(CXX) $(CXXFLAGS) json_text_test.cpp -o $$d/t && $$d/t > $$d/out && \
	python3 -I -c 'import json,sys; json.load(open(sys.argv[1]))' $$d/out && \
	echo "json_text: strict JSON, packets unchanged"
