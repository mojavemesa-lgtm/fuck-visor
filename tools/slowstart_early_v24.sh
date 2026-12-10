#!/bin/bash
# slowstart_early_v24.sh (v2.4 candidate; the v2.3 pinned copy is slowstart_early.sh, untouched) MODE   (MODE = log | redo)  - EARLY slow-start check, called by swap_daemon.sh between bring-up and daemon launch.
# One I/Q dump ~0.5 s after tune (same command as tools/slowstart_fptest.sh), pulled to the PC, fingerprint by tools/txoff_fp.py (g = I.std/Q.std).
# Prints `EARLY g=.. rho=.. circ=.. verdict=SLOW|OK ms=..`; writes the log fragment to $SS_EARLY_FILE (read by slowstart_guard_v23.sh).
# Exit 0 = go on and start the daemon. Exit 4 = SLOW and MODE=redo (swap_daemon.sh then exits 4 BEFORE the daemon starts).
# Dump or pull or maths failure -> `early=ERR`, exit 0 (normal late judge decides). Opt-in research tool: see notes/research/slowstart-early-1209.md
T=$(dirname "$(readlink -f "$0")"); MODE=${1:-log}
GMAX=1.12   # GUARD: g = I.std/Q.std on the +0.5 s single-chain (mask 0x04) dump; g or 1/g above this = SLOW. Set from batch 1: good g max 1.064, slow 1.177, midpoint 1.12 (notes/research/slowstart-early-1209.md)
G0MAX=1.20   # GUARD: ANT0's own limit for the switch target (g or 1/g above this = SLOW), set 2026-12-09 from the probe, notes/research/v2.4-install-1209.md "Step 2 result": healthy ANT0 dumps (n=8 starts, +0.5 s, tx on air) g 1.105-1.158 (mean 1.127, sd 0.017), also 1.116 and 1.121 on the two starts where ANT2 was slow, so ANT0 normally reads ABOVE the ANT2/ANT3 limit 1.12. 1.20 = 0.042 above the worst healthy ANT0 (1.158). It is above the weakest ANT2 slow start seen (1.177), so a mild ANT0 slow start would pass; strong ones (g 1.4-1.6) are caught. No ANT0-slow dump exists yet, so this is a healthy-side limit only; recheck when one comes up.
# SS_EARLY_PROBE=1 : research probe, default OFF. On every start also dump ANT0 (0x01) and ANT3 (0x08) right after the ANT2 dump and print/log their g and circ (`EARLY PROBE ...`). It only measures: verdict, switch and exit code are not changed (the start is ~2 s longer).
CMAX=0.14   # GUARD: circ = |mean(x*x)|/mean(|x|^2) on the same +0.5 s ANT2 dump; circ >= this = SLOW (OR'd with GMAX), ANT2 dump only. Evidence 2026-12-09 (early b1+b2, switch b1): good starts circ max 0.112 (40 good), slow starts circ min 0.158 (5 starts, g 1.118-1.423). 0.14 = margin 0.028 above worst good, 0.018 below weakest slow (midpoint 0.135). Switch targets (ANT3/ANT0) are judged on g only: ANT3 circ in the dual capture was 0.14-0.23 even in good starts, so a circ rule there would reject a good antenna; their circ is only logged.
EF=${SS_EARLY_FILE:-/dev/null}
t0=$(date +%s%N); W=$(mktemp -d)
fail(){ ms=$(( ($(date +%s%N)-t0)/1000000 )); echo "EARLY ERR ($1) ms=$ms"; echo "early=ERR ems=$ms" > "$EF"; rm -rf "$W"; exit 0; }
# dump_fp MASK -> sets g rho circ V (OK|SLOW); returns 1 on any dump/pull/maths failure (text in ERRTXT)
# bw 4 = bandwidth code used by the daemon path, tune 95e = 5584 MHz tune word, iq FILE 0x00080000 (bytes) 0x00103100 (capture register) MASK (antenna mask: 0x01 ANT0, 0x02 ANT1, 0x04 ANT2 default, 0x08 ANT3)
dump_fp(){ local m=$1 L; ERRTXT=; g=; rho=; circ=; V=
  if [ "$m" = 0x04 ]; then   # first dump: also does bw + tune (as before, unchanged)
    adb shell 'cd /data/local/tmp; rm -f early.iq; ./s2_usb3_ctl bw 4 >/dev/null; ./s2_usb3_ctl tune 95e >/dev/null; sleep 0.5; ./s2_usb3_ctl iq /data/local/tmp/early.iq 0x00080000 0x00103100 0x04 >/dev/null' >/dev/null 2>&1 || { ERRTXT=dump; return 1; }
  else   # switch-mode extra dump: radio is already tuned, only the antenna mask differs
    adb shell "cd /data/local/tmp; rm -f early.iq; ./s2_usb3_ctl iq /data/local/tmp/early.iq 0x00080000 0x00103100 $m >/dev/null" >/dev/null 2>&1 || { ERRTXT="dump $m"; return 1; }
  fi
  rm -f "$W/early.iq"; adb pull /data/local/tmp/early.iq "$W/early.iq" >/dev/null 2>&1 || { ERRTXT=pull; return 1; }
  [ -s "$W/early.iq" ] || { ERRTXT=empty; return 1; }
  L=$(python3 -I "$T/txoff_fp.py" "$W/early.iq" 2>&1)
  g=$(echo "$L" | sed -n 's/.* g=\([0-9.]*\).*/\1/p'); rho=$(echo "$L" | sed -n 's/.* rho=\([-+0-9.]*\).*/\1/p'); circ=$(echo "$L" | sed -n 's/.* circ=\([0-9.]*\).*/\1/p')
  [ -n "$g" ] || { ERRTXT="fp: $L"; return 1; }
  [ -n "$SS_EARLY_KEEPDIR" ] && cp "$W/early.iq" "$SS_EARLY_KEEPDIR/early.$(date +%H%M%S).$m.iq"
  local lim=$GMAX; [ "$m" = 0x01 ] && lim=$G0MAX   # per-antenna limit: ANT0 has its own
  V=$(awk -v g="$g" -v m="$lim" 'BEGIN{r=(g>1)?g:1/g; print (r>m)?"SLOW":"OK"}'); TRIG=; [ "$V" = SLOW ] && TRIG=g
  if [ "$m" = 0x04 ] && [ "$(awk -v c="$circ" -v m="$CMAX" 'BEGIN{print (c>=m)?1:0}')" = 1 ]; then [ "$V" = SLOW ] && TRIG=g+circ || TRIG=circ; V=SLOW; fi   # second trigger: circ rule, ANT2 dump only
}
dump_fp 0x04 || fail "$ERRTXT"
g2=$g; V2=$V; rho2=$rho; circ2=$circ; TRIG2=$TRIG
if [ "${SS_EARLY_PROBE:-0}" = 1 ]; then   # probe only: measure ANT0 and ANT3 on this start, change nothing below
  dump_fp 0x01; PG0=${g:--}; PC0=${circ:--}; PE0=$ERRTXT; dump_fp 0x08; PG3=${g:--}; PC3=${circ:--}; PE3=$ERRTXT
  g=$g2; V=$V2; rho=$rho2; circ=$circ2; TRIG=$TRIG2; ERRTXT=
  echo "EARLY PROBE g2=$g2 c2=$circ2 g0=$PG0 c0=$PC0 g3=$PG3 c3=$PC3${PE0:+ err0=$PE0}${PE3:+ err3=$PE3}"
  [ -n "$SS_PROBE_FILE" ] && echo "$(date +%H:%M:%S) g2=$g2 c2=$circ2 g0=$PG0 c0=$PC0 g3=$PG3 c3=$PC3" >> "$SS_PROBE_FILE"
fi
[ -n "$SS_EARLY_FORCE_SLOW" ] && [ "$MODE" = switch ] && { echo "EARLY TEST ONLY: pretending the ANT2 dump (g=$g2) was SLOW"; V2=SLOW; }   # TEST ONLY: exercises the switch path on a good start
if [ "$MODE" = switch ] && [ "$V2" = SLOW ]; then
  # SWITCH (notes/research/slowstart-switch-1209.md): the default antenna (ANT2) looks slow; try ANT3 (0x08) then ANT0 (0x01) with the same dump + threshold; first one that passes is used.
  # No silent fallback: every branch below prints and logs which antenna was chosen and why.
  PICK=; G3=; G0=; C3=; C0=
  dump_fp 0x08; [ -n "$ERRTXT" ] && echo "EARLY switch: ANT3 dump failed ($ERRTXT)"; G3=$g; C3=$circ; [ "$V" = OK ] && PICK=0x08
  if [ -z "$PICK" ]; then dump_fp 0x01; [ -n "$ERRTXT" ] && echo "EARLY switch: ANT0 dump failed ($ERRTXT)"; G0=$g; C0=$circ; [ "$V" = OK ] && PICK=0x01; fi
  ms=$(( ($(date +%s%N)-t0)/1000000 )); rm -rf "$W"
  if [ -n "$PICK" ]; then
    if [ "$PICK" = 0x08 ]; then A=3; else A=0; fi
    echo "EARLY g2=$g2 SLOW(trig=$TRIG2 circ2=$circ2) -> SWITCH to ANT$A (mask $PICK) g3=${G3:--} c3=${C3:--} g0=${G0:--} c0=${C0:--} ms=$ms"
    echo "early=SWITCH g2=$g2 c2=$circ2 trig=$TRIG2 ant=$A g3=${G3:--} c3=${C3:--} g0=${G0:--} c0=${C0:--} ems=$ms" > "$EF"; echo "$PICK" > "${SS_EARLY_AMASK_FILE:-/dev/null}"; exit 0
  fi
  if [ "${SS_EARLY_NOREDO:-}" = 1 ]; then   # guard is in log mode: never redo, daemon starts on the default antenna
    echo "EARLY g2=$g2 SLOW, ANT3 g3=${G3:--} ANT0 g0=${G0:--} none passes; log mode, no redo, staying on ANT2 (0x04) ms=$ms"
    echo "early=SLOW g2=$g2 c2=$circ2 trig=$TRIG2 g3=${G3:--} c3=${C3:--} g0=${G0:--} c0=${C0:--} switch=none ems=$ms" > "$EF"; exit 0
  fi
  echo "EARLY g2=$g2 SLOW, ANT3 g3=${G3:--} ANT0 g0=${G0:--} none passes -> exit 4 (normal early redo) ms=$ms"
  echo "early=SLOW g2=$g2 c2=$circ2 trig=$TRIG2 g3=${G3:--} c3=${C3:--} g0=${G0:--} c0=${C0:--} switch=none ems=$ms" > "$EF"; exit 4
fi
ms=$(( ($(date +%s%N)-t0)/1000000 )); rm -rf "$W"
echo "EARLY g=$g2 rho=$rho2 circ=$circ2 verdict=$V2${TRIG2:+ trig=$TRIG2} ms=$ms"
echo "early=$V2 g=$g2 rho=$rho2 circ=$circ2 ems=$ms" > "$EF"
[ "$MODE" = redo ] && [ "$V2" = SLOW ] && exit 4
exit 0
