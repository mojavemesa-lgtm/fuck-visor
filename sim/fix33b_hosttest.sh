#!/bin/bash
# fix33b host test: fix33 test + D1..D3 (overrun-drop flag, holdover clock never wraps). Optional arg1 = daemon source (default fix33b);
# run with s2_sdr_daemon_fix33.c to see it FAIL on the old rules (no g_ov_dropped / cvbs_since: compile error).
set -e
S=$(dirname "$(readlink -f "$0")"); D=${SCRATCH:-$S/../.build-check}/fix33b-ht; mkdir -p $D
SRC=${1:-$S/s2_sdr_daemon_fix33b.c}
sed -n '/^static s64 bulk_xfer(/,/^static s64 wt_mod(/p' $SRC | sed '$d' > $D/m7_block.h
sed -n '/^static u64 cvbs_since(/p;/^static u32 req_a1(/,/^}/p' $SRC >> $D/m7_block.h
cc -O1 -Wall -Wextra -Wno-unused-function -Wno-unused-variable -I$D -o $D/fix33b_hosttest $S/fix33b_hosttest.c
$D/fix33b_hosttest
