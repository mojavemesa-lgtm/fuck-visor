#!/bin/bash
# Build the fix33b radio-side daemon (aarch64 static, freestanding): fix33 + no USB reopen for overrun-dropped windows, holdover clock never wraps (v1 standard).
# Needs clang + lld. Output: bin/s2_sdr_daemon.fix33b (build output, git-ignored). Work dir: .build-check/fix33b (or $SCRATCH).
set -e
S=$(dirname "$(readlink -f "$0")"); D=${SCRATCH:-$S/../.build-check}/fix33b; mkdir -p "$D" "$S/../bin"
cp "$S"/s2_sdr_daemon_fix33b.c "$S"/fm_cvbs_demod_fix32.c "$S"/fm_cvbs_demod_fix32.h "$D"/
cd "$D"
F="-fuse-ld=lld --target=aarch64-linux-gnu -mcpu=cortex-a53 -O3 -Wall -Wextra -fno-stack-protector -ffreestanding -fno-builtin -nostdlib -static -Wl,--build-id=none -Wl,-z,noseparate-code -Wl,-z,max-page-size=4096"
clang $F -o d33b s2_sdr_daemon_fix33b.c fm_cvbs_demod_fix32.c
cp d33b "$S/../bin/s2_sdr_daemon.fix33b"
sha256sum "$S/../bin/s2_sdr_daemon.fix33b"
