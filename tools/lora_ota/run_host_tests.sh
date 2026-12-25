#!/bin/bash
# Build and run the C++ host tests in parallel, with address and undefined
# behaviour checks. Usage: tools/lora_ota/run_host_tests.sh [test_name ...]
cd "$(dirname "$0")" || exit 1
out=$(mktemp -d); trap 'rm -rf "$out"' EXIT
for c in monocypher monocypher-ed25519; do gcc -O1 -I../../lib/Monocypher/src -c "../../lib/Monocypher/src/$c.c" -o "$out/$c.o" || exit 1; done
run() {
    g++ -std=c++17 -O1 -Wall -Wextra -fsanitize=address,undefined -fno-sanitize-recover=all -Iinclude -I../../include \
        -I../../lib/Monocypher/src "$1.cpp" "$out"/*.o -lz -lcrypto -o "$out/$1" 2>"$out/$1.log" &&
        { [ "$1" != test_signed_manifest ] || set -- "$1" testdata/signed_manifest_v1.txt; } &&
        timeout 60 "$out/$1" "${@:2}" >>"$out/$1.log" 2>&1 && echo "ok   $1" && return
    echo "FAIL $1"; head -12 "$out/$1.log"; touch "$out/failed"
}
[ $# -gt 0 ] || set -- $(ls test_*.cpp | sed 's/\.cpp$//')
for t in "$@"; do while [ "$(jobs -rp | wc -l)" -ge 6 ]; do wait -n; done; run "$t" & done
wait
[ ! -e "$out/failed" ]
