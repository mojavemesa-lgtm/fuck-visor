#!/bin/bash
set -e
S=${SIM:-$(dirname "$(readlink -f "$0")")}; D=${BUILD:-$PWD/build26}; mkdir -p $D
cp $S/s2_sdr_daemon_fix26.c $S/fm_cvbs_demod_fix9.c $S/fm_cvbs_demod_fix9.h $D/
cd $D
F="-fuse-ld=lld --target=aarch64-linux-gnu -mcpu=cortex-a53 -O3 -Wall -Wextra -fno-stack-protector -ffreestanding -fno-builtin -nostdlib -static -Wl,--build-id=none -Wl,-z,noseparate-code -Wl,-z,max-page-size=4096"
clang $F -o d26 s2_sdr_daemon_fix26.c fm_cvbs_demod_fix9.c
cp d26 ${OUT:-$D/s2_sdr_daemon.fix26}
sha256sum ${OUT:-$D/s2_sdr_daemon.fix26}
