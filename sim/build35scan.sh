#!/bin/bash
# builds bin/s2_sdr_daemon.fix35scan = fix35 + analog.cmd "scan-ant" (-DDAEMON_SCANANT; asks hook cmd 20, writes one "scanant ..." line to peek.txt).
# The pinned bin/s2_sdr_daemon.fix35 is NOT touched; the default build is rebuilt and must keep its md5 (a0081f31...).
set -e
S=$(dirname "$(readlink -f "$0")"); D=${SCRATCH:-$S/../.build-check}/fix35scan; mkdir -p "$D" "$S/../bin"
cp "$S"/cs_expand.h "$S"/hook_m7pick_cs/cs_lut.h "$S"/s2_sdr_daemon_fix35.c "$S"/fm_cvbs_demod_fix32.c "$S"/fm_cvbs_demod_fix32.h "$D"/
cd "$D"
F="-fuse-ld=lld --target=aarch64-linux-gnu -mcpu=cortex-a53 -O3 -Wall -Wextra -fno-stack-protector -ffreestanding -fno-builtin -nostdlib -static -Wl,--build-id=none -Wl,-z,noseparate-code -Wl,-z,max-page-size=4096"
clang $F -o d35chk s2_sdr_daemon_fix35.c fm_cvbs_demod_fix32.c
[ "$(md5sum < d35chk | cut -c1-32)" = a0081f31d13dfa77de2f73efa5a771c2 ] && echo "default build still = pinned fix35 (a0081f31...)" || { echo "ABORT: default build md5 changed"; exit 1; }
clang $F -DDAEMON_SCANANT -o d35scan s2_sdr_daemon_fix35.c fm_cvbs_demod_fix32.c
cp d35scan "$S/../bin/"s2_sdr_daemon.fix35scan
md5sum "$S/../bin/"s2_sdr_daemon.fix35scan
