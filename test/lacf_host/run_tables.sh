#!/bin/sh
# Packed LACF tables against the original ones, then the reference vectors when the
# checkout of aprs-compression-proposal (branch proposal-3.0.0-dev.2) is given.
# Usage: test/lacf_host/run_tables.sh [proposal directory]
set -e
cd "$(dirname "$0")/../.."
B=$(mktemp -d "${TMPDIR:-/tmp}/lacf-tables.XXXXXX")
trap 'rm -rf "$B"' EXIT
L=lib/LacfFrame/src T=test/lacf_host
CC="gcc -std=c99 -O2 -Wall -Wno-unused-function -I$L -I$L/impl -I$T/reference"
$CC -DNAME=ref_c -DMODEL=model_hybridB_comment.c -c $T/table_unit.c -o "$B/ref_c.o"
$CC -DNAME=ref_i -DMODEL=model_hybridB_info_native.c -c $T/table_unit.c -o "$B/ref_i.o"
$CC -fsanitize=address,undefined -DPACKED -DNAME=pack_c -DMODEL=packed_comment.h -c $T/table_unit.c -o "$B/pack_c.o"
$CC -fsanitize=address,undefined -DPACKED -DNAME=pack_i -DMODEL=packed_info_native.h -c $T/table_unit.c -o "$B/pack_i.o"
$CC -fsanitize=address,undefined $T/table_test.c "$B"/*.o -o "$B/table_test"
"$B/table_test"
[ -n "$1" ] || exit 0
$CC -I"$1/tools/hb3" "$1/tools/hb3/hb3_test.c" $L/hb3.c $L/hbi.c $L/hbc.c -o "$B/hb3_test"
cd "$1"
"$B/hb3_test" check test/vectors_hb3_v2.txt
for f in relay relay_chain relay_edge; do
    "$B/hb3_test" relaycheck test/vectors_hb3_${f}_v2.txt
    "$B/hb3_test" relaytocheck test/vectors_hb3_${f}_v2.txt
done
"$B/hb3_test" capcheck test/vectors_hb3_cap_v2.txt
"$B/hb3_test" passcheck test/vectors_hb3_passthrough_v2.txt
"$B/hb3_test" passtopathcheck test/vectors_hb3_passthrough_v2.txt
n=$(grep -v '^#' test/vectors_hb3_reject_v2.txt | awk '{print $1}' | "$B/hb3_test" recv | grep -vc '^-$' || true)
echo "rejection vectors: $n accepted (must be 0)"
[ "$n" = 0 ]
