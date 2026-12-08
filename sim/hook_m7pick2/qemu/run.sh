#!/bin/bash
# qemu Cortex-M7 harness for s2_pairfast.h: hosttest.c built for ARM with the REAL LDM inline asm
# (no FMD_HOST_GATHER), files read through semihosting. Usage: sim/hook_m7pick2/qemu/run.sh [files=2]
set -e
H=$(cd "$(dirname "$0")/.." && pwd); B=${SCRATCH:-/tmp/fv}/fix31/qemu; mkdir -p $B
N=${1:-2}
arm-none-eabi-gcc -mcpu=cortex-m7 -mthumb -O2 -Wall -DPF_ARM=$N -I$H --specs=rdimon.specs \
  -T $H/qemu/an500.ld $H/qemu/start.c $H/hosttest.c -lm -o $B/ht_pf_m7.elf
arm-none-eabi-objdump -d $B/ht_pf_m7.elf | grep -c "ldmia.*r4, r5, r6, r7, r8, r9, sl, fp" | sed 's/^/LDM8 instructions in the ARM build: /'
timeout 1800 qemu-system-arm -M mps2-an500 -cpu cortex-m7 -nographic -monitor none -serial none \
  -semihosting-config enable=on,target=native -kernel $B/ht_pf_m7.elf
