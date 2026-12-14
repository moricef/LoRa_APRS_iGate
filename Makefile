.PHONY: test-digi test-return-route clean-digi-test clean-return-route-test

.PHONY: test-ota-rendezvous
test-ota-rendezvous:
	mkdir -p .pio/host-tests
	$(CXX) -std=c++11 -Wall -Wextra -Werror -Iinclude tools/lora_ota/test_rendezvous.cpp -o .pio/host-tests/ota-rendezvous
	.pio/host-tests/ota-rendezvous

.PHONY: test-ota-manifest
test-ota-manifest:
	mkdir -p .pio/host-tests
	$(CC) -std=c99 -O2 -Wall -Wextra -Werror -Ilib/Monocypher/src -c lib/Monocypher/src/monocypher.c -o .pio/host-tests/monocypher.o
	$(CC) -std=c99 -O2 -Wall -Wextra -Werror -Ilib/Monocypher/src -c lib/Monocypher/src/monocypher-ed25519.c -o .pio/host-tests/monocypher-ed25519.o
	$(CXX) -std=c++17 -Wall -Wextra -Werror -Itools/lora_ota/include -Ilib/Monocypher/src tools/lora_ota/test_signed_manifest.cpp .pio/host-tests/monocypher.o .pio/host-tests/monocypher-ed25519.o -o .pio/host-tests/ota-signed-manifest
	.pio/host-tests/ota-signed-manifest tools/lora_ota/testdata/signed_manifest_v1.txt

test-digi:
	$(MAKE) -C test/digi-host test

test-return-route:
	$(MAKE) -C test/return_route_host test

clean-digi-test:
	$(MAKE) -C test/digi-host clean

clean-return-route-test:
	$(MAKE) -C test/return_route_host clean
