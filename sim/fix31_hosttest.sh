#!/bin/bash
# host (x86) test build of fix31: same source with -DHOSTTEST; optional tsan: ./fix31_hosttest.sh tsan
set -e
S=${SIM:-$(dirname "$(readlink -f "$0")")}; D=${SCRATCH:-/tmp/fv}/fix31/host; mkdir -p $D/out
cd $S
X=""; [ "$1" = tsan ] && X="-fsanitize=thread"
clang -O1 -g $X -DHOSTTEST -DODJI_DIR="\"$D/out\"" -I$S -w -o $D/ht${1:+_$1} fix31_hosttest.c fm_cvbs_demod_fix9.c -lm -lpthread
echo built $D/ht${1:+_$1}
# fix31: also the fix28 m7 USB/fallback test on fix31's own block, then run the fix29-derived test (+ fix31 routing)
H=${SCRATCH:-/tmp/fv}/fix31/ht28; mkdir -p $H
# fix31: the block uses the cmd-20 defines (declared above it in the daemon) -> put them first
( grep -E '^#define (CMD_FM_DEMOD_PAIR_FAST|PF_TRAILER_MAGIC) ' $S/s2_sdr_daemon_fix31.c; sed -n '/^static s64 bulk_xfer(/,/^static s64 wt_mod(/p' $S/s2_sdr_daemon_fix31.c | sed '$d' ) > $H/m7_block.h
cc -O1 -Wall -Wextra -Wno-unused-function -Wno-unused-variable -I$H -o $H/fix28_hosttest $S/fix28_hosttest.c
$H/fix28_hosttest | tail -1
[ -z "$1" ] && (cd $D && ./ht | grep 'PASS\|FAIL')
