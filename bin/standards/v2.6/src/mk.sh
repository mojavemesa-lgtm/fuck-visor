#!/bin/sh
clang --target=aarch64-linux-gnu -fuse-ld=lld -mcpu=cortex-a53 -O3 -Wall -Wextra -fno-stack-protector -ffreestanding -fno-builtin -nostdlib -static -Wl,--build-id=none -Wl,-z,noseparate-code -Wl,-z,max-page-size=4096 -o ${1:-s2_sdr_daemon.new} s2_sdr_daemon.c fm_cvbs_demod.c analog_routes.c 2>&1 | grep -c warning
