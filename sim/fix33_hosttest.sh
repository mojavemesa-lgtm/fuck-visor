#!/bin/bash
# fix33 host test: extract the daemon's USB-read + m7 block (bulk_xfer .. wt_mod) from s2_sdr_daemon_fix33.c and run
# fix33_hosttest.c (fix28 checks with ov off = fix32 behaviour, then overlap section C).
set -e
S=$(dirname "$(readlink -f "$0")"); D=${SCRATCH:-"$S"/../.build-check}/fix33-ht; mkdir -p "$D"
sed -n '/^static s64 bulk_xfer(/,/^static s64 wt_mod(/p' "$S"/s2_sdr_daemon_fix33.c | sed '$d' > "$D"/m7_block.h
sed -n '/^static u32 req_a1(/,/^}/p' "$S"/s2_sdr_daemon_fix33.c >> "$D"/m7_block.h   # the hint helper (outside the block)
cc -O1 -Wall -Wextra -Wno-unused-function -Wno-unused-variable -I"$D" -o "$D"/fix33_hosttest "$S"/fix33_hosttest.c
"$D"/fix33_hosttest "$@"
