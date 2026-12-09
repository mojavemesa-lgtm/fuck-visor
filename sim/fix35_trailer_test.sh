#!/bin/bash
# F6: builds + runs fix35_trailer_test.c against the daemon's REAL m7_strip_trailer (cut from s2_sdr_daemon_fix35.c, first line "static int m7_strip_trailer" to the first "}" at column 0)
set -e; S="$(cd "$(dirname "$0")" && pwd)"; D=${SCRATCH:-$S/../.build-check}/fix35-trailer; mkdir -p "$D"
awk '/^static int m7_strip_trailer/{f=1} f{print} f&&/^}/{exit}' "$S/s2_sdr_daemon_fix35.c" > "$D/strip_real.inc"
[ "$(wc -l < "$D/strip_real.inc")" -gt 20 ] || { echo "extract failed"; exit 1; }
gcc -Wall -I"$D" -I"$S" -I"$S/hook_m7pick_cs" -o "$D/t" "$S/fix35_trailer_test.c" && "$D/t"
