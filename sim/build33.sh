#!/bin/bash
# Build the fix33 radio-side daemon (aarch64 static, freestanding) = fix32 demod + overlap hint (off until "set-overlap 1").
# Needs clang + lld. Output: bin/s2_sdr_daemon.fix33 (build output, git-ignored). Work dir: .build-check/fix33 (or $SCRATCH).
set -e
S=$(dirname "$(readlink -f "$0")"); D=${SCRATCH:-$S/../.build-check}/fix33; mkdir -p "$D" "$S/../bin"
cp "$S"/s2_sdr_daemon_fix33.c "$S"/fm_cvbs_demod_fix32.c "$S"/fm_cvbs_demod_fix32.h "$D"/
cd "$D"
F="-fuse-ld=lld --target=aarch64-linux-gnu -mcpu=cortex-a53 -O3 -Wall -Wextra -fno-stack-protector -ffreestanding -fno-builtin -nostdlib -static -Wl,--build-id=none -Wl,-z,noseparate-code -Wl,-z,max-page-size=4096"
clang $F -o d33 s2_sdr_daemon_fix33.c fm_cvbs_demod_fix32.c
cp d33 "$S/../bin/s2_sdr_daemon.fix33"
sha256sum "$S/../bin/s2_sdr_daemon.fix33"
