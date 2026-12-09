#!/bin/bash
# builds bin/s2_ap_hook_g3.m7pick-cs.bin (same toolchain/flags as ov + -DM7_CS); limit: HOOK_ITCM 24K in s2_ap_hook.ld
set -e; cd "$(dirname "$0")"; O=${SCRATCH:-$PWD/../../.build-check}/hookcs; mkdir -p "$O"
arm-none-eabi-gcc -mcpu=cortex-m7 -mthumb -Os -ffreestanding -fno-builtin -nostdlib -Wall -Wextra -DTARGET_G3_1400 -DM7_FA -DM7_OV -DM7_CS -T s2_ap_hook.ld hook_m7pick_cs.c -o $O/cs.elf
arm-none-eabi-objcopy -O binary $O/cs.elf ../../bin/s2_ap_hook_g3.m7pick-cs.bin
ls -l ../../bin/s2_ap_hook_g3.m7pick-cs.bin; sha256sum ../../bin/s2_ap_hook_g3.m7pick-cs.bin; arm-none-eabi-size $O/cs.elf
