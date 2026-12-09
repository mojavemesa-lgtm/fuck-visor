#!/bin/bash
# Build the fix34 radio-side daemon (aarch64 static, freestanding): first continuous-ring (cs) daemon, trailer counters.
# Needs clang + lld. Output: bin/s2_sdr_daemon.fix34 (build output, git-ignored). Work dir: .build-check/fix34 (or $SCRATCH).
set -e
S=$(dirname "$(readlink -f "$0")"); D=${SCRATCH:-$S/../.build-check}/fix34; mkdir -p "$D" "$S/../bin"
cp "$S"/s2_sdr_daemon_fix34.c "$S"/fm_cvbs_demod_fix32.c "$S"/fm_cvbs_demod_fix32.h "$D"/
cd "$D"
F="-fuse-ld=lld --target=aarch64-linux-gnu -mcpu=cortex-a53 -O3 -Wall -Wextra -fno-stack-protector -ffreestanding -fno-builtin -nostdlib -static -Wl,--build-id=none -Wl,-z,noseparate-code -Wl,-z,max-page-size=4096"
clang $F -o d34 s2_sdr_daemon_fix34.c fm_cvbs_demod_fix32.c
cp d34 "$S/../bin/s2_sdr_daemon.fix34"
sha256sum "$S/../bin/s2_sdr_daemon.fix34"
