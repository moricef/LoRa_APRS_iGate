#!/bin/sh
# Usage: test/lacf_host/run.sh <corpus TNC2>
set -e
cd "$(dirname "$0")/../.."
B=$(mktemp -d "${TMPDIR:-/tmp}/lacf3-host.XXXXXX")
trap 'rm -rf "$B"' EXIT
L=lib/LacfFrame/src
for c in hb3 hbi hbc; do gcc -std=c99 -O2 -Wall -DHB_FAST -I$L -c $L/$c.c -o "$B/$c.o"; done
g++ -std=c++17 -O2 -Wall -Wextra -Werror -Iinclude -I$L test/lacf_host/test_rewrite.cpp src/lacf_frame.cpp src/native_aprs.cpp src/rxt_protocol.cpp "$B"/hb3.o "$B"/hbi.o "$B"/hbc.o -o "$B/test_rewrite"
"$B/test_rewrite" "$1"
