#!/bin/bash
# runs the real cs discriminator asm on an emulated Cortex-M7; prints PASS/FAIL (output in .build-check/hookcs/q
set -e; cd "$(dirname "$0")"; O=${SCRATCH:-$PWD/../../.build-check}/hookcs/q; mkdir -p "$O"
arm-none-eabi-gcc -mcpu=cortex-m7 -mthumb -O1 -ffreestanding -nostdlib -Wall -Wextra -T cs_asm_qemu.ld cs_asm_qemu.c -o $O/t.elf
timeout 60 qemu-system-arm -M mps2-an500 -cpu cortex-m7 -nographic -semihosting-config enable=on,target=native -kernel $O/t.elf 2>&1 | tail -8
