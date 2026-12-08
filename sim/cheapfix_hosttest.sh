#!/bin/bash
# cheapfix (12-08): apply each patch in sim/patches/ to a temp copy of fix30 (alone, then all together), build each copy the
# sim/build30.sh way (aarch64 clang, into scratch, NOT into bin/), and run sim/cheapfix_hosttest.c on the daemon's own text.
# Also runs the OLD code (plain fix30 startup, fix21 skip block) to show the bugs: those runs must FAIL their cases.
# Usage: sim/cheapfix_hosttest.sh [base.c]   (default sim/s2_sdr_daemon_fix30.c; fix31 can be passed when it exists)
set -e
S=${SIM:-$(dirname "$(readlink -f "$0")")}; P=$S/patches; BASE=${1:-$S/s2_sdr_daemon_fix30.c}
D=${SCRATCH:-/tmp/fv}/cheapfix/ht; rm -rf $D; mkdir -p $D
F="-fuse-ld=lld --target=aarch64-linux-gnu -mcpu=cortex-a53 -O3 -Wall -Wextra -fno-stack-protector -ffreestanding -fno-builtin -nostdlib -static -Wl,--build-id=none -Wl,-z,noseparate-code -Wl,-z,max-page-size=4096"
H="cc -O1 -Wall -Wextra -Wno-unused-function -Wno-unused-variable -Wno-unused-parameter"
bad=0
variant() {   # name patch...
    local n=$1; shift; local V=$D/$n; mkdir -p $V
    cp $BASE $V/s2_sdr_daemon_fix30.c; cp $S/fm_cvbs_demod_fix9.c $S/fm_cvbs_demod_fix9.h $V/
    for p in "$@"; do (cd $V && patch -s -p2 --no-backup-if-mismatch < $P/$p) || { echo "VARIANT $n: patch $p does NOT apply"; bad=1; return; }; done
    (cd $V && clang $F -o d30 s2_sdr_daemon_fix30.c fm_cvbs_demod_fix9.c 2> build.log) && ! grep -q "warning\|error" $V/build.log \
        && echo "VARIANT $n: aarch64 build OK, no warnings ($(sha256sum $V/d30 | cut -c1-12))" || { echo "VARIANT $n: BUILD FAILED/WARNINGS"; cat $V/build.log; bad=1; }
    sed -n '/^static s64 bulk_xfer(/,/^static s64 wt_mod(/p' $V/s2_sdr_daemon_fix30.c | sed '$d' > $V/m7_block.h
    if grep -q '^static int s2_startup_ping' $V/m7_block.h; then A="-DHAVE_SP -DHAVE_SP_EXPECT=1"; else A="-DHAVE_SP_EXPECT=0"; fi
    $H -DTEST_A $A -I$V -o $V/ta $S/cheapfix_hosttest.c && { $V/ta > $V/ta.out; ra=$?; } || ra=$?
    echo "  test A ($A): $(tail -1 $V/ta.out)"; [ $ra = 0 ] || { bad=1; cat $V/ta.out; }
    if grep -q 'DSK-BEGIN' $V/s2_sdr_daemon_fix30.c; then
        sed -n '/DSK-BEGIN/,/DSK-END/p' $V/s2_sdr_daemon_fix30.c > $V/dsk_block.h
        $H -DTEST_B -I$V -o $V/tb $S/cheapfix_hosttest.c && { $V/tb > $V/tb.out; rb=$?; } || rb=$?
        echo "  test B: $(tail -1 $V/tb.out)"; sed 's/^/    /' $V/tb.out | head -4; [ $rb = 0 ] || { bad=1; cat $V/tb.out; }
    fi
}
set +e
echo "== old code (must reproduce both bugs) =="
variant plain
sed -n '/^static u32 g_skip_on;/,/^static u32 wt_commit(/p' $S/s2_sdr_daemon_fix21.c | sed '$d' > $D/fix21_sk.h
$H -DTEST_B_OLD -I$D -o $D/tbo $S/cheapfix_hosttest.c && $D/tbo > $D/tbo.out; echo "  fix21 skip try2: $(tail -1 $D/tbo.out)"; grep -q '^PASS' $D/tbo.out || bad=1
echo "== patches =="
variant p01 01-startup-ping-sync.patch
variant p02 02-deadskip-toggle.patch
variant p0102 01-startup-ping-sync.patch 02-deadskip-toggle.patch
echo; [ $bad = 0 ] && echo "ALL PASS (old code fails where expected; every patch applies, builds, passes)" || { echo "SOME CHECK FAILED"; exit 1; }
