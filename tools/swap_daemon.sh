#!/bin/bash
# usage: swap_daemon.sh [--onradio] fix3|fix4|...|fix9 ; swaps goggles daemon, re-runs bring-up, starts daemon at D7 5584
# NOW DEFAULT ON (was opt-in) 2026-12-09: ODJI_L1C2=write tools/swap_daemon.sh --std fix30  -> bring-up checks 5 L1C2 words (0x7302a710/a798/a79c/a860/a890) and, only if ALL match fw1600 stock, applies the AnalG3N mute-lock (dead third gone). ODJI_L1C2=read = read+compare only. Env is passed through to sdr/s2_ap_bringup.py (OpenDJI tree, backup .bak-20261209-l1c2). Undo = ODJI_L1C2=read (or off).
#   NO ARGUMENTS = fix33b + ov hook + AMASK 0x04 since 2026-12-09 (25.5 fields/s; see line 13). Before that: NO ARGUMENTS = the STANDARD (since 2026-12-08 01:56): fix14 + set-gate 0 (~22 fps live vs fix11 ~11; fix11 has no set-gate, notes/radio-gate.md). Was (12-07 23:35): fix11 + on-radio hook + radio demod, presend 1, sleep 0, window 30,
#   workers 2 (seemed smoother; locked frames 74% -> 87-89% vs workers 1, notes/fix11.md). Before: fix9 (22:42).
#   --onradio : bring-up pushes the on-radio-demod hook blob (s2_ap_hook_g3.onradio.bin, needed for fix9 "set-demod radio").
#   UPDATE 2026-12-09: NO ARGUMENTS = fix35 + cs hook (continuous ring follower) + AMASK 0x04 (~34 fields/s, 15-min soak clean). UNDO = `tools/swap_daemon.sh --old` = fix33b + ov hook + AMASK 0x04 (25.5 fields/s, the former no-arg path).
#               Default (no flag): old hook blob, unchanged behaviour.
set -e
# 2026-12-09 BANDAID slow start (notes/BANDAID-slowstart.md): every full start-up is wrapped by tools/slowstart_guard.sh, which judges the
# start from the daemon's lock share, logs it on the goggles and (MODE=redo) repeats the start-up up to 3 times when it came up slow.
# Off switches: SLOWSTART=off, or MODE=off in tools/slowstart.conf; detect-and-log-only: SLOWSTART=log or MODE=log. Not used for status, DRYRUN or the fake-ODJI tests.
if [ -z "$SS_INNER" ] && [ "$1" != status ] && [ -z "$DRYRUN" ] && [ -z "$ODJI" ] && [ "${SLOWSTART:-$(sed -n 's/^MODE=//p' "$(dirname "$0")/slowstart.conf" 2>/dev/null | tail -1)}" != off ]; then
  # 2026-12-09 v2.3: the early check + antenna switch is the DEFAULT: EARLY=switch in tools/slowstart.conf (off = v2.2 guard only). One-off override: SLOWSTART_EARLY=off|log|redo|switch.
  SLOWSTART_EARLY=${SLOWSTART_EARLY-$(sed -n 's/^EARLY=//p' "$(dirname "$0")/slowstart.conf" 2>/dev/null | tail -1)}; export SLOWSTART_EARLY
  GSH=slowstart_guard.sh; case "${SLOWSTART_EARLY:-off}" in log|redo|switch) GSH=slowstart_guard_v23.sh;; esac   # v23 = guard + early check; the pinned v2.2 guard stays untouched
  # 2026-12-09 v2.4: guard v24 (= v23 + early_v24 + picker start) is used when the conf has a PICKER= line (or SLOWSTART_PICKER is set); the v2.3 conf has none, so a v2.3 restore runs the pinned v2.3 guard + early check unchanged
  case "${SLOWSTART_EARLY:-off}" in log|redo|switch) if [ -n "$SLOWSTART_PICKER" ] || grep -q '^PICKER=' "$(dirname "$0")/slowstart.conf" 2>/dev/null; then GSH=slowstart_guard_v24.sh; fi;; esac
  exec bash "$(dirname "$0")/$GSH" run "$0" "$@"
fi
# 2026-12-09 DRYRUN=1: offline check. adb, python3 (bring-up), cp, mv, sleep are replaced by functions that only PRINT "DRY ..." lines, so nothing
# touches the goggles or the OpenDJI dir. Read-only commands (sha256sum, cmp, date) still run for real. Unset = no change in behaviour.
if [ -n "$DRYRUN" ] && [ "$DRYRUN" != 0 ]; then
  adb(){ echo "DRY adb $*"; }; python3(){ echo "DRY python3 $*"; }; cp(){ echo "DRY cp $*"; }; sleep(){ :; }
fi
# Credit: the L1C2 mute-lock words and the click despiker come from AnalG3N (LAP87/AnalG3N, MIT licence, codeberg.org/yi5/AnalG3N), see CREDITS.md.
# DEFAULT 2026-12-09: ODJI_L1C2=write (5 L1C2 mute-lock words, bring-up reads them back;.
# OPT-OUT: run with ODJI_L1C2=read (check only, stock words stay) or ODJI_L1C2=off (nothing), e.g. ODJI_L1C2=read tools/swap_daemon.sh --std fix32
export ODJI_L1C2=${ODJI_L1C2-write}
# 2026-12-09 STANDARDS: v1, v2, ... come from tools/standards.tsv (see STANDARDS.md). No argument = the newest (last) line; --old = v1.
#   tools/swap_daemon.sh status  -> prints the version on the goggles (marker file + running daemon md5 vs the table).
STD_TSV=$(dirname "$0")/standards.tsv; STD_MARK=/data/local/tmp/analog_version
std_row(){ awk -F'\t' -v v="$1" '!/^#/ && NF>=9 && ((v=="" && $5!="analg3n") || $1==v) {r=$0} END{print r}' "$STD_TSV"; }
# 2026-12-10: rows with hook label analg3n (v2.6) are not loaded by this script (no arg = newest of OUR rows); restore them with tools/restore_v26.sh
if [ "$1" = status ] && [ $# -eq 1 ]; then
  M=$(adb shell "cat $STD_MARK 2>/dev/null" | tr -d '\r\n '); P=$(adb shell 'pidof s2_sdr_daemon' | tr -d '\r' | awk '{print $1}')
  if [ -n "$P" ]; then D=$(adb shell "md5sum /proc/$P/exe" | awk '{print $1}'); else D=; fi
  W=$(awk -F'\t' -v d="$D" '!/^#/ && NF>=9 && $4==d {printf "%s ", $1}' "$STD_TSV" | sed 's/ $//')   # several versions can share one daemon (v2, v2.1): list all
  echo "marker: ${M:-none}   daemon running: $([ -n "$P" ] && echo "yes pid $P" || echo NO)   daemon md5: ${D:-none}   table match: ${W:-none}"
  if [ -n "$W" ] && [ -n "$M" ] && echo " $W " | grep -qF " $M "; then echo "$M"; else echo "unknown/test build"; fi
  exit 0
fi
STDVER=
if [ "$1" = "--old" ] && [ $# -eq 1 ]; then set -- v1; fi
if [ $# -eq 0 ]; then set -- ""; NOARG=1; fi
if [ -n "$NOARG" ] || echo "$1" | grep -qE '^v[0-9]+(\.[0-9]+)?$'; then
  ROW=$(std_row "$1"); [ -n "$ROW" ] || { echo "ABORT: no such version '$1' in $STD_TSV"; exit 1; }
  IFS='	' read -r STDVER _ SD_D SD_DM SD_HV SD_HF SD_HM _ _ <<<"$ROW"
  [ "$SD_HV" = analg3n ] && { echo "$STDVER is the AnalG3N stack: use tools/restore_v26.sh (DRYRUN=1 to preview)"; exit 1; }
  SD_ROOT=$(dirname "$0")/..
  [ "$(md5sum "$SD_ROOT/bin/s2_sdr_daemon.$SD_D" 2>/dev/null | cut -c1-32)" = "$SD_DM" ] || { echo "ABORT: $STDVER daemon bin/s2_sdr_daemon.$SD_D md5 is not $SD_DM"; exit 1; }
  [ "$(md5sum "$SD_ROOT/$SD_HF" 2>/dev/null | cut -c1-32)" = "$SD_HM" ] || { echo "ABORT: $STDVER pinned hook $SD_HF md5 is not $SD_HM"; exit 1; }
  echo "standard $STDVER: daemon $SD_D ($SD_DM) + hook $SD_HV ($SD_HM) + AMASK ${AMASK:-0x04}"
  set -- --onradio "$SD_D"; STD=1; HOOK_VARIANT=$SD_HV; HOOK_PIN=$SD_ROOT/$SD_HF
fi
# marker on the goggles: the version name after a successful swap; removed after any non-standard (test) swap
write_marker(){ if [ -n "$STDVER" ]; then adb shell "echo $STDVER > $STD_MARK" && echo "marker: $STDVER written to goggles $STD_MARK"; else adb shell "rm -f $STD_MARK"; echo "marker removed (test build, no version)"; fi; }
if [ "$1" = "--std" ]; then shift; set -- --onradio "$1"; STD=1; fi   # --std fixN = standard settings on another build (2026-12-08)
BR=
if [ "$1" = "--onradio" ]; then BR=--onradio; shift; fi
# 2026-12-09 despike: FIXV=<daemon name> picks the daemon build (e.g. FIXV=fix32 = fix30mrc + AnalG3N click despiker, "set-despike on|off|status"); not set = unchanged
[ -n "$FIXV" ] && set -- "$FIXV"
# 2026-12-08 ant4: the hook blob must match the daemon. fix25+ reads the new slot word (mask read-back) -> ant4 blob
# (s2_ap_hook_g3.ant4.bin: any 1..15 chain mask passes through); fix19..24 reject slot > 1 -> they keep the onradio blob.
case "$1" in
  fix28*) export ODJI_HOOK=m7fast; BR=--onradio; echo "hook blob: m7fast (fix28 pair)";;
  fix29*) export ODJI_HOOK=pairpick; BR=--onradio; echo "hook blob: pairpick (fix29 pair)";;
# 2026-12-09 fix33 = fix32 + overlap hint (off until "set-overlap 1"): pair it with HOOK_VARIANT=ov, e.g. AMASK=0x04 HOOK_VARIANT=ov tools/swap_daemon.sh --std fix33 (nothing else changes; no args still installs fix14)
  # 2026-12-09 try6: the cs hook (128-byte diag block, raw output, trailer bit26) pairs ONLY with fix35. fix35 default = cs; fix35 also reads ov replies (checked in sim/s2_sdr_daemon_fix35.c), so HOOK_VARIANT=ov is allowed.
  fix35*) export ODJI_HOOK=m7pick HOOK_VARIANT=${HOOK_VARIANT-cs}; BR=--onradio; echo "hook blob: m7pick${HOOK_VARIANT:+-$HOOK_VARIANT} (fix35 pair; continuous-ring follower 'cs' by default; HOOK_VARIANT=ov also works)";;
  fix34*) export ODJI_HOOK=m7pick HOOK_VARIANT=${HOOK_VARIANT-ov}; BR=--onradio; echo "hook blob: m7pick${HOOK_VARIANT:+-$HOOK_VARIANT} (fix34 pair; default now ov since try6: the cs hook needs fix35)";;
  fix33b*) export ODJI_HOOK=m7pick HOOK_VARIANT=${HOOK_VARIANT-ov}; BR=--onradio; echo "hook blob: m7pick${HOOK_VARIANT:+-$HOOK_VARIANT} (fix33b pair; default HOOK_VARIANT=ov since 12-10 = overlap self-starts; HOOK_VARIANT=fa = no overlap)";;
  fix30*|fix32*|fix33*) export ODJI_HOOK=m7pick HOOK_VARIANT=${HOOK_VARIANT-settlegap}; BR=--onradio; echo "hook blob: m7pick${HOOK_VARIANT:+-$HOOK_VARIANT} (fix30 pair; default HOOK_VARIANT=settlegap since 12-09, HOOK_VARIANT= empty = plain m7pick)";;
  fix25*|fix26*|fix27*) export ODJI_HOOK=ant4; BR=--onradio; echo "hook blob: ant4 (fix25 pair)";;
  *) if [ "$ODJI_HOOK" = ant4 ]; then echo "ODJI_HOOK=ant4 ignored: $1 needs the old onradio blob"; unset ODJI_HOOK; fi;;
esac
# 2026-12-09 try6 pairing guard: the cs hook only works with daemon fix35 (a different daemon would misread the 128-byte diag block / raw reply).
if [ "$HOOK_VARIANT" = cs ]; then case "$1" in fix35*) ;; *) echo "ABORT: HOOK_VARIANT=cs needs daemon fix35 (got $1). Use: HOOK_VARIANT=cs tools/swap_daemon.sh --std fix35"; exit 1;; esac; fi
# 2026-12-09 (review F11): the bring-up reads the hook blob from $ODJI/sdr/. Copy bin/s2_ap_hook_g3.m7pick-$HOOK_VARIANT.bin there with a sha
# check, HARD STOP if it cannot be placed (before this, only the daemon was pushed and a missing blob silently ran the old hook).
HB_ODJI=${ODJI:?set ODJI to your OpenDJI checkout}
if [ -n "$HOOK_VARIANT" ]; then
  HB_SRC=${HOOK_PIN:-$(dirname "$0")/../bin/s2_ap_hook_g3.m7pick-$HOOK_VARIANT.bin}; HB_DST=$HB_ODJI/sdr/s2_ap_hook_g3.m7pick-$HOOK_VARIANT.bin
  # 2026-12-09: the cs hook bin is not built yet; never fall back to a stale copy in $ODJI for it
  if [ "$HOOK_VARIANT" = cs ] && [ ! -f "$HB_SRC" ]; then echo "ABORT: hook bin missing: $HB_SRC (HOOK_VARIANT=cs; build sim/hook_m7pick_cs first). Revert/default: tools/swap_daemon.sh (no args)"; exit 1; fi
  if [ -f "$HB_SRC" ]; then
    if ! cmp -s "$HB_SRC" "$HB_DST"; then [ -f "$HB_DST" ] && cp "$HB_DST" "$HB_DST.bak-$(date +%Y%m%d-%H%M%S)"; cp "$HB_SRC" "$HB_DST" || { echo "ABORT: cannot copy hook blob to $HB_DST"; exit 1; }; echo "copied hook blob $HOOK_VARIANT to $HB_DST"; fi
    HB_A=$(sha256sum "$HB_SRC" | cut -c1-64); HB_B=$(sha256sum "$HB_DST" | cut -c1-64)
    [ "$HB_A" = "$HB_B" ] || { [ -n "$DRYRUN" ] && [ "$DRYRUN" != 0 ] && { echo "DRY: sha check skipped (cp is stubbed)"; true; } || { echo "ABORT: hook blob sha mismatch ($HB_A vs $HB_B)"; exit 1; } }
    echo "hook blob sha ${HB_A:0:12} ($HOOK_VARIANT) in place"
  elif [ ! -f "$HB_DST" ]; then echo "ABORT: no hook blob for HOOK_VARIANT=$HOOK_VARIANT (neither $HB_SRC nor $HB_DST)"; exit 1; fi
fi
# mrc blob + fix30mrc daemon: after the start, 'set-mrc status' must report magic 0x3143524d (word 11), else HARD STOP (blob did not load)
mrc_magic_check(){
  case "$HOOK_VARIANT" in *mrc*) case "$1" in fix30mrc*) ;; *) return 0;; esac;; *) return 0;; esac
  sleep 2; adb shell "echo 'set-mrc status' >> /data/local/tmp/odji/analog.cmd"; sleep 3
  if adb shell "tail -40 /data/local/tmp/odji/peek.txt" | grep -qi "mrc 11 .*3143524d"; then echo "MRC magic 0x3143524d OK (blob loaded)"
  else echo "ABORT: set-mrc status did not return magic 0x3143524d: the MRC blob is NOT running. Undo: HOOK_VARIANT=settlegap tools/swap_daemon.sh --std fix30"; exit 1; fi
}
# NOTE: the case globs fix30*/fix32*/fix33* (hook pick) and fix33* (here, AMASK, std settings) also match fix33b, so --std fix33b works; tested by FIXN=fix33b tools/test_swap_fix33.sh
# 2026-12-09 fix round 2: overlap self-start. Only for --std fix33* WITH HOOK_VARIANT=ov (the one hook that can use it): send
# 'set-overlap 1' after the standard settings, so a re-swap does not silently lose it. Every other mode/variant: nothing sent.
ov_autostart(){
  [ "$HOOK_VARIANT" = ov ] || return 0
  case "$1" in fix33*|fix34*|fix35*) ;; *) return 0;; esac
  adb shell "echo 'set-overlap 1' >> /data/local/tmp/odji/analog.cmd"; echo "overlap: set-overlap 1 sent (fix33 + HOOK_VARIANT=ov self-start)"
}
# 2026-12-08 fix28: push the local build if the goggles' copy differs (fix28 was never pushed by this script -> "cp: bad ..." fail)
L=$(dirname "$0")/../bin/s2_sdr_daemon.$1
if [ -f "$L" ]; then H=$(sha256sum "$L" | cut -c1-64); R=$(adb shell "sha256sum /data/local/tmp/s2_sdr_daemon.$1 2>/dev/null" | cut -c1-64)
  if [ "$H" != "$R" ]; then adb push "$L" /data/local/tmp/s2_sdr_daemon.$1 >/dev/null && echo "pushed bin/s2_sdr_daemon.$1 (${H:0:8}; goggles had ${R:0:8})"; fi; fi
adb shell 'pkill -x s2_sdr_daemon; i=0; while pidof s2_sdr_daemon >/dev/null && [ $i -lt 50 ]; do sleep 0.1; i=$((i+1)); done' || true  # wait for exit: cp onto a running binary fails 'Text file busy' (2026-12-08)
adb shell "cp /data/local/tmp/s2_sdr_daemon.$1 /data/local/tmp/s2_sdr_daemon && chmod 755 /data/local/tmp/s2_sdr_daemon"
AM=; if [ -n "$STD" ]; then case "$1" in fix2[5-9]*|fix3[0-9]*) AM=${AMASK:-0x04};; esac; fi
# SWAPFAST=1 (DEFAULT since 2026-12-08 23:30 live test; SWAPFAST=0 = old sleep path; added 2026-12-08): same commands, same order, without the fixed sleeps.
#   - bring-up output gets [+seconds] stamps (first real per-step timing of the bring-up)
#   - daemon start + wait-until-ready (analog.status rewritten = the daemon has passed its "skip old analog.cmd lines" read,
#     s2_sdr_daemon_fix30.c:2551-2561) in ONE adb call, instead of a blind "sleep 3"
#   - all settings in ONE append (the daemon parses every new line in one pass, in order: fix30.c:2592-2753), instead of
#     sleep 3 + sleep 1 per line (12 s). Only for --std fix25+ (the antenna-mask builds); anything else runs the old path.
#   SWAPFAST_SETTLE=s (default 1) = extra wait after ready, before set-mode (sdrs_agent RFIC margin; 0 untested).
#   ODJI=path overrides the OpenDJI dir (offline test with a fake bring-up: tools/test_swapfast.sh).
ODJI=${ODJI:?set ODJI to your OpenDJI checkout}
SWAPFAST=${SWAPFAST-1}   # DEFAULT ON since 2026-12-08 live test (23.7 s vs 35.2 s); SWAPFAST=0 = old path
FAST=; if [ -n "$SWAPFAST" ] && [ "$SWAPFAST" != 0 ]; then if [ -n "$AM" ]; then FAST=1; else echo "SWAPFAST ignored: only for --std fix25+ (old path runs)"; fi; fi
T0=$(date +%s.%N)
mark(){ awk -v t0="$T0" -v m="$*" 'BEGIN{"date +%s.%N"|getline n; printf "[+%6.2f] SWAPFAST %s\n", n-t0, m}'; }
stamp(){ awk -v t0="$T0" '{c="date +%s.%N"; c|getline n; close(c); printf "[+%6.2f] %s\n", n-t0, $0; fflush()}'; }
if [ -n "$FAST" ]; then
  mark "bring-up start"
  ( set -o pipefail; cd "$ODJI" && python3 -u sdr/s2_ap_bringup.py $BR 2>&1 | stamp )
  mark "bring-up done"
  # EARLY slow-start check (opt-in, off unless SLOWSTART_EARLY=log|redo; notes/research/slowstart-early-1209.md): one I/Q dump before the daemon starts; exit 4 = slow, redo (guard v23)
  # SLOWSTART_EARLY=switch: on an early SLOW the check tries ANT3 then ANT0 and, if one is clean, the mask it wrote to SS_EARLY_AMASK_FILE replaces AM (notes/research/slowstart-switch-1209.md)
  if [ "${SLOWSTART_EARLY:-off}" = log ] || [ "${SLOWSTART_EARLY:-off}" = redo ] || [ "${SLOWSTART_EARLY:-off}" = switch ]; then
    [ -n "$SS_EARLY_AMASK_FILE" ] || SS_EARLY_AMASK_FILE=$(mktemp); export SS_EARLY_AMASK_FILE; : > "$SS_EARLY_AMASK_FILE"
    erc=0; bash "$(dirname "$0")/${SS_EARLY_SCRIPT:-slowstart_early.sh}" "$SLOWSTART_EARLY"   # v2.4 guard sets SS_EARLY_SCRIPT=slowstart_early_v24.sh || erc=$?
    SWM=$(cat "$SS_EARLY_AMASK_FILE" 2>/dev/null); [ -n "$SWM" ] && { mark "EARLY switch: antenna mask $AM -> $SWM"; AM=$SWM; }
    [ $erc -eq 4 ] && { mark "EARLY says slow start: exit 4 before the daemon starts"; exit 4; }
  fi
  # GUARD: ready-poll limit 100 x 0.1 s = 10 s (the old path waited a blind 3 s); prints NOTREADY and the old 3 s wait follows.
  R=$(adb shell 'd=/data/local/tmp/odji; [ -s $d/analog.cmd ] && mv $d/analog.cmd $d/analog.cmd.$(date +%Y%m%d-%H%M%S); touch $d/analog.cmd
    s0=$(stat -c "%i:%Y:%s" $d/analog.status 2>/dev/null)
    nohup /data/local/tmp/s2_sdr_daemon --daemon >$d/sdr-daemon.log 2>&1 </dev/null &
    i=0; while [ $i -lt 100 ]; do s1=$(stat -c "%i:%Y:%s" $d/analog.status 2>/dev/null)
      if [ -n "$s1" ] && [ "$s1" != "$s0" ]; then echo "READY after $i x 0.1 s"; exit 0; fi; sleep 0.1; i=$((i+1)); done
    echo NOTREADY')
  if [ "${R#READY}" != "$R" ]; then mark "daemon $R"
  else mark "GUARD: daemon ready-poll hit its 10 s limit ($R) -> old blind sleep 3"; sleep 3; fi
  sleep "${SWAPFAST_SETTLE:-1}"
  adb shell "printf 'set-amask $AM\\nset-mode analog band D ch 7 freq 5584\\nset-demod radio\\nset-presend 1\\nset-sleep 0\\nset-window 30\\nset-workers 2\\nset-gate 0\\nset-amask $AM\\n' >> /data/local/tmp/odji/analog.cmd"
  mark "settings sent in one append: amask $AM, set-mode D7 5584, demod radio, presend 1, sleep 0, window 30, workers 2, gate 0 (settle ${SWAPFAST_SETTLE:-1} s)"
  adb shell 'pgrep -a s2_sdr_daemon; sha256sum /data/local/tmp/s2_sdr_daemon'
  ov_autostart "$1"
  mrc_magic_check "$1"; write_marker
  exit 0
fi
cd "$ODJI" && python3 sdr/s2_ap_bringup.py $BR
# fresh analog.cmd per daemon start: the daemon reads only the first 16 KB of it (static cbuf[16384]); once the history grew past that
# (found 2026-12-08 03:05 at 19970 B) every new command was silently ignored. Old history kept as analog.cmd.<date>.
adb shell 'd=/data/local/tmp/odji; [ -s $d/analog.cmd ] && mv $d/analog.cmd $d/analog.cmd.$(date +%Y%m%d-%H%M%S); touch $d/analog.cmd'
adb shell 'nohup /data/local/tmp/s2_sdr_daemon --daemon >/data/local/tmp/odji/sdr-daemon.log 2>&1 </dev/null &'
sleep 3
# 2026-12-08 09:45: the antenna mask goes in WITH set-mode. The daemon starts in AUTO4 (no override) and skips any analog.cmd lines
# present at its start, so set-amask sent ~12 s later (after the settings below) left AUTO4 free to switch masks in the first
# seconds of capture (peek: 'auto4 switch 0x04->0x08' 4 s after a fix28 start, 09:0x). AMASK=0 still asks for AUTO4.
if [ -n "$AM" ]; then adb shell "printf 'set-amask $AM\\nset-mode analog band D ch 7 freq 5584\\n' >> /data/local/tmp/odji/analog.cmd"; echo "antenna mask: $AM sent with set-mode (standard = ANT2 fixed; AMASK=0 = AUTO4)"
else adb shell 'echo "set-mode analog band D ch 7 freq 5584" >> /data/local/tmp/odji/analog.cmd'; fi
sleep 3
if [ -n "$STD" ]; then adb shell 'echo "set-demod radio" >> /data/local/tmp/odji/analog.cmd'; sleep 1
  for c in "set-presend 1" "set-sleep 0" "set-window 30" "set-workers 2" "set-gate 0"; do adb shell "echo '$c' >> /data/local/tmp/odji/analog.cmd"; sleep 1; done;
  # fix the antenna diversity picked (stops the per-pass diversity probe): 14 -> 20 seq/s live 2026-12-08
  if [ "${1#fix25}" != "$1" ] || [ "${1#fix26}" != "$1" ] || [ "${1#fix27}" != "$1" ] || [ "${1#fix28}" != "$1" ] || [ "${1#fix29}" != "$1" ] || [ "${1#fix30}" != "$1" ] || [ "${1#fix32}" != "$1" ] || [ "${1#fix33}" != "$1" ] || [ "${1#fix34}" != "$1" ] || [ "${1#fix35}" != "$1" ]; then AM=${AMASK:-0x04}; adb shell "echo 'set-amask $AM' >> /data/local/tmp/odji/analog.cmd"; echo "antenna mask: $AM (standard = ANT2 fixed; AMASK=0 = AUTO4)"; else
  sleep 3; A=$(adb exec-out "head -c 29 /data/local/tmp/odji/sdr-canvas.bin" | od -An -tu1 -j28 -N1 | tr -d " "); [ "$A" = 0 ] && A=1; [ -n "$A" ] && adb shell "echo 'set-antenna $A' >> /data/local/tmp/odji/analog.cmd" && echo "antenna fixed: $A"; fi; fi  # byte 28 = ant_sel (0 = auto), not the diversity pick; auto costs ~25% fps (16-17 vs 22-24/s, 12-08 03:19); 1 = tonight's every pick
adb shell 'pgrep -a s2_sdr_daemon; sha256sum /data/local/tmp/s2_sdr_daemon'
ov_autostart "$1"
mrc_magic_check "$1"; write_marker
