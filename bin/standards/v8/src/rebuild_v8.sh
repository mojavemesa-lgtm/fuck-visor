#!/bin/sh
# rebuild_v8.sh <AnalG3N git clone> <out dir>   -- rebuild the v8 (test 16) daemon, CP hook and AP hook from source and print their md5.
# Needs: a clone of https://codeberg.org/yi5/AnalG3N (commits 2365b05 = v9.1 and 995f23b = v9.2.0 + NTSC V-sign fix), clang + ld.lld,
# arm-none-eabi-gcc (Cortex-M7 DSP cores). Reads the patches next to this script and ../../v2.6/src/analg3n-full.patch + mk.sh.
# Expected md5 (bin/standards/v8/MD5SUMS): daemon b1f56218..., CP hook 81daee93..., AP hook bf568329...  GPL-3.0-or-later (AnalG3N) applies to the result.
S=$(dirname "$(readlink -f "$0")"); G=$1; O=$(readlink -f "${2:-v8-build}")
rm -rf "$O"; mkdir -p "$O/dm" "$O/hk"
# daemon = upstream 2365b05 + v2.6 patch + our v2.6-to-v8 daemon patch (flywheel pause compensation, CP offload, Lanczos chroma, full-field window)
git -C "$G" archive 2365b05 sdr | tar x -C "$O/dm"
( cd "$O/dm" && patch -p1 -s < "$S/../../v2.6/src/analg3n-full.patch" && patch -p1 -s < "$S/daemon-v2.6-to-v8.patch" && cd sdr && sh "$S/../../v2.6/src/mk.sh" daemon.out >/dev/null; true )
echo "daemon   $(md5sum < "$O/dm/sdr/daemon.out" | cut -c1-32)"
# hooks = upstream 995f23b + hooks patch
git -C "$G" archive 995f23b sdr | tar x -C "$O/hk"
( cd "$O/hk" && patch -p1 -s < "$S/hooks-v9.2-to-v8.patch" && cd sdr &&
  arm-none-eabi-gcc -mcpu=cortex-m7 -mthumb -Os -ffreestanding -fno-builtin -nostdlib -Wall -Wextra -fno-stack-protector -T s2_cp_hook.ld s2_cp_hook.c -o cp.elf && arm-none-eabi-objcopy -O binary cp.elf cp.bin &&
  arm-none-eabi-gcc -mcpu=cortex-m7 -mthumb -Os -ffreestanding -fno-builtin -nostdlib -Wall -Wextra -DTARGET_G3_1400 -T s2_ap_hook.ld s2_ap_hook.c -o ap.elf && arm-none-eabi-objcopy -O binary ap.elf ap.bin )
echo "CP hook  $(md5sum < "$O/hk/sdr/cp.bin" | cut -c1-32)"
echo "AP hook  $(md5sum < "$O/hk/sdr/ap.bin" | cut -c1-32)"
# receiver script = upstream installer/payload/s2_rf_switch.sh (995f23b) + rf_switch-v7-v8.patch
git -C "$G" show 995f23b:installer/payload/s2_rf_switch.sh > "$O/s2_rf_switch.test1.sh" && ( cd "$O" && patch -s s2_rf_switch.test1.sh < "$S/rf_switch-v7-v8.patch" )
echo "rf script $(md5sum < "$O/s2_rf_switch.test1.sh" | cut -c1-32)"
