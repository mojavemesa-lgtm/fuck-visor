#!/bin/bash
# Build the fix35 radio-side daemon (aarch64 static, freestanding): fix32 demod + continuous-ring (cs) expansion of the radio add-on output, v2 standard.
# Needs clang + lld. Output: bin/s2_sdr_daemon.fix35 (build output, git-ignored). Work dir: .build-check/fix35 (or $SCRATCH).
set -e
S=$(dirname "$(readlink -f "$0")"); D=${SCRATCH:-$S/../.build-check}/fix35; mkdir -p "$D" "$S/../bin"
cp "$S"/cs_expand.h "$S"/hook_m7pick_cs/cs_lut.h "$S"/s2_sdr_daemon_fix35.c "$S"/fm_cvbs_demod_fix32.c "$S"/fm_cvbs_demod_fix32.h "$D"/
cd "$D"
F="-fuse-ld=lld --target=aarch64-linux-gnu -mcpu=cortex-a53 -O3 -Wall -Wextra -fno-stack-protector -ffreestanding -fno-builtin -nostdlib -static -Wl,--build-id=none -Wl,-z,noseparate-code -Wl,-z,max-page-size=4096"
clang $F -o d35 s2_sdr_daemon_fix35.c fm_cvbs_demod_fix32.c
cp d35 "$S/../bin/s2_sdr_daemon.fix35"
sha256sum "$S/../bin/s2_sdr_daemon.fix35"
