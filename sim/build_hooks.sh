#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Build the radio-side (Cortex-M7) hook blobs that tools/swap_daemon.sh loads:
#   settlegap = sim/hook_m7pick/hook_m7pick.c + sim/patches/03-m7pick-settle-gap-stall-fix.patch  -> bin/s2_ap_hook_g3.m7pick-settlegap.bin
#   fa        = sim/hook_m7pick_fa/hook_m7pick_fa.c built with -DM7_FA (settle gap already in that source) -> bin/s2_ap_hook_g3.m7pick-fa.bin
#   ov        = sim/hook_m7pick_ov/hook_m7pick_ov.c built with -DM7_FA -DM7_OV (fa + capture next field during demod; needs daemon fix33 + "set-overlap 1") -> bin/s2_ap_hook_g3.m7pick-ov.bin
#   cs        = continuous-ring hook (hook_m7pick_cs, v2 standard) -> bin/s2_ap_hook_g3.m7pick-cs.bin
#   plain     = unpatched hook_m7pick.c -> bin/s2_ap_hook_g3.m7pick.bin
# Usage: sim/build_hooks.sh [settlegap|fa|ov|cs|plain|all]   (default all). Needs arm-none-eabi-gcc + objcopy, patch.
# Build line = the one documented in the hook sources (-Os, freestanding, Cortex-M7 Thumb, TARGET_G3_1400 = fw 1600 address set).
# Output goes to ../bin (build output, do not commit; add bin/ and .build-hooks/ to .gitignore). Work dir: $SCRATCH/hookbuild (default: <repo>/.build-hooks).
set -e
S=${SIM:-$(dirname "$(readlink -f "$0")")}; B=$S/../bin; W=${SCRATCH:-$S/../.build-hooks}
CC=${CROSS:-arm-none-eabi-}
command -v ${CC}gcc >/dev/null || { echo "ERROR: ${CC}gcc not found (install gcc-arm-none-eabi)"; exit 1; }
F="-mcpu=cortex-m7 -mthumb -Os -ffreestanding -fno-builtin -nostdlib -Wall -Wextra -DTARGET_G3_1400"
mkdir -p "$B"
build(){ # $1 = name, $2 = source dir, $3 = .c name, $4 = extra flags, $5 = patch file or empty
  local d=$W/$1; rm -rf "$d"; mkdir -p "$d"
  cp "$S"/hook_m7pick/*.h "$S"/hook_m7pick/s2_ap_hook.ld "$d"/        # shared headers + linker script
  cp "$S/$2/$3" "$d"/; cp "$S/$2"/*.h "$d"/ 2>/dev/null || true       # variant-specific headers (fa: fast2, bench data)
  [ -n "$5" ] && (cd "$d" && patch -s "$3" < "$5")                # single-file patch applied to the copy
  (cd "$d" && ${CC}gcc $F $4 -T s2_ap_hook.ld "$3" -o "$1.elf" && ${CC}objcopy -O binary "$1.elf" "$1.bin")
  cp "$d/$1.bin" "$B/s2_ap_hook_g3.m7pick$6.bin"; sha256sum "$B/s2_ap_hook_g3.m7pick$6.bin"
}
case "${1:-all}" in
  settlegap|all) build settlegap hook_m7pick hook_m7pick.c "" "$S/patches/03-m7pick-settle-gap-stall-fix.patch" -settlegap;;&
  fa|all)        build fa hook_m7pick_fa hook_m7pick_fa.c "-DM7_FA" "" -fa;;&
  ov|all)        build ov hook_m7pick_ov hook_m7pick_ov.c "-DM7_FA -DM7_OV" "" -ov;;&
  cs|all)        build cs hook_m7pick_cs hook_m7pick_cs.c "-DM7_FA -DM7_OV -DM7_CS" "" -cs;;&
  plain|all)     build plain hook_m7pick hook_m7pick.c "" "" "";;&
  settlegap|fa|ov|cs|plain|all) ;;
  *) echo "usage: $0 [settlegap|fa|ov|cs|plain|all]"; exit 1;;
esac
