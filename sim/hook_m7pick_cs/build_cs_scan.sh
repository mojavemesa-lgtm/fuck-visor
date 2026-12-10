#!/bin/bash
# builds bin/s2_ap_hook_g3.m7pick-csscan.bin = the pinned cs hook (v2.2, md5 d102a898...) + CMD_ANT_SCAN (20) via -DM7_SCANANT.
# The pinned bin/s2_ap_hook_g3.m7pick-cs.bin is NOT touched. Also rebuilds the default into scratch and checks it still has the pinned md5.
# limit: HOOK_ITCM 24K in s2_ap_hook.ld (csscan is 512 B bigger than cs).
set -e; cd "$(dirname "$0")"; O=${SCRATCH:-$PWD/../../.build-check}/hookcs; mkdir -p "$O"
B="-mcpu=cortex-m7 -mthumb -Os -ffreestanding -fno-builtin -nostdlib -Wall -Wextra -DTARGET_G3_1400 -DM7_FA -DM7_OV -DM7_CS"
arm-none-eabi-gcc $B -T s2_ap_hook.ld hook_m7pick_cs.c -o $O/cs_chk.elf 2>/dev/null; arm-none-eabi-objcopy -O binary $O/cs_chk.elf $O/cs_chk.bin
[ "$(md5sum < $O/cs_chk.bin | cut -c1-32)" = d102a89840536cebcaad0af255c4b418 ] && echo "default build still = pinned v2.2 hook (d102a898...)" || { echo "ABORT: default build md5 changed"; exit 1; }
arm-none-eabi-gcc $B -DM7_SCANANT -T s2_ap_hook.ld hook_m7pick_cs.c -o $O/csscan.elf
arm-none-eabi-objcopy -O binary $O/csscan.elf ../../bin/s2_ap_hook_g3.m7pick-csscan.bin
ls -l ../../bin/s2_ap_hook_g3.m7pick-csscan.bin; md5sum ../../bin/s2_ap_hook_g3.m7pick-csscan.bin; arm-none-eabi-size $O/csscan.elf
