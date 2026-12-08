#!/bin/bash
set -e
S=${SIM:-$(dirname "$(readlink -f "$0")")}; D=${SCRATCH:-/tmp/fv}/fix30/b; mkdir -p $D
cp $S/s2_sdr_daemon_fix30.c $S/fm_cvbs_demod_fix9.c $S/fm_cvbs_demod_fix9.h $D/
cd $D
F="-fuse-ld=lld --target=aarch64-linux-gnu -mcpu=cortex-a53 -O3 -Wall -Wextra -fno-stack-protector -ffreestanding -fno-builtin -nostdlib -static -Wl,--build-id=none -Wl,-z,noseparate-code -Wl,-z,max-page-size=4096"
clang $F -o d30 s2_sdr_daemon_fix30.c fm_cvbs_demod_fix9.c
mkdir -p $S/../bin; cp d30 $S/../bin/s2_sdr_daemon.fix30
sha256sum $S/../bin/s2_sdr_daemon.fix30
