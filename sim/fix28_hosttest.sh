#!/bin/bash
# Extract the fix28 USB-read + m7 block of the daemon source and run the host test (optionally on a real payload file).
# 12-08b: block = bulk_xfer .. s2_recv (+ s2_resync, m7_fall_back), so the fake-USB fallback tests run the daemon's own reply path.
#   --old SRC : compile the same fake-USB scenario against an older fix28 source (-DOLD; shows the bug it had: expect FAIL lines)
set -e
S=${SIM:-$(dirname "$(readlink -f "$0")")}; D=${SCRATCH:-/tmp/fv}/fix28/ht; mkdir -p $D
SRC=$S/s2_sdr_daemon_fix28.c; DEF=
if [ "$1" = "--old" ]; then SRC=$2; DEF=-DOLD; shift 2; fi
sed -n '/^static s64 bulk_xfer(/,/^static s64 wt_mod(/p' $SRC | sed '$d' > $D/m7_block.h
cc -O1 -Wall -Wextra -Wno-unused-function -Wno-unused-variable $DEF -I$D -o $D/fix28_hosttest $S/fix28_hosttest.c
$D/fix28_hosttest "$@"
