#!/bin/sh
# same recipe as the daemon (notes/frame-rate.md:21): clang + lld, aarch64, static, freestanding
# yuv_neon.c is a separate object because arm_neon.h (clang stdint.h) and the host stdlib.h used by stb cannot share one file
cd "$(dirname "$0")" && F="--target=aarch64-linux-gnu -mcpu=cortex-a53 -O3 -Wall -Wextra -fno-stack-protector -ffreestanding -fno-builtin" && clang $F -c -o yuv_neon.o yuv_neon.c && clang -fuse-ld=lld $F -nostdlib -static -Wl,--build-id=none -Wl,-z,noseparate-code -Wl,-z,max-page-size=4096 -o odji_canvas_tx odji_canvas_tx.c yuv_neon.o
