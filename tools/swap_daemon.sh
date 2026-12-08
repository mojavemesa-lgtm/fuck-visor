#!/bin/bash
# usage: swap_daemon.sh [--onradio] fix3|fix4|...|fix9 ; swaps goggles daemon, re-runs bring-up, starts daemon at D7 5584
#   NO ARGUMENTS = the STANDARD (since 2026-12-08 01:56): fix14 + set-gate 0 (~22 fps live vs fix11 ~11; fix11 has no set-gate, notes/radio-gate.md). Was (12-07 23:35): fix11 + on-radio hook + radio demod, presend 1, sleep 0, window 30,
#   workers 2 (owner saw it smoother; locked frames 74% -> 87-89% vs workers 1, notes/fix11.md). Before: fix9 (22:42).
#   --onradio : bring-up pushes the on-radio-demod hook blob (s2_ap_hook_g3.onradio.bin, needed for fix9 "set-demod radio").
#               Default (no flag): old hook blob, unchanged behaviour.
set -e
if [ $# -eq 0 ]; then set -- --onradio fix14; STD=1; fi
if [ "$1" = "--std" ]; then shift; set -- --onradio "$1"; STD=1; fi   # --std fixN = standard settings on another build (2026-12-08)
BR=
if [ "$1" = "--onradio" ]; then BR=--onradio; shift; fi
# 2026-12-08 ant4: the hook blob must match the daemon. fix25+ reads the new slot word (mask read-back) -> ant4 blob
# (s2_ap_hook_g3.ant4.bin: any 1..15 chain mask passes through); fix19..24 reject slot > 1 -> they keep the onradio blob.
case "$1" in
  fix25*|fix26*) export ODJI_HOOK=ant4; BR=--onradio; echo "hook blob: ant4 (fix25 pair)";;
  *) if [ "$ODJI_HOOK" = ant4 ]; then echo "ODJI_HOOK=ant4 ignored: $1 needs the old onradio blob"; unset ODJI_HOOK; fi;;
esac
adb shell 'pkill -x s2_sdr_daemon; i=0; while pidof s2_sdr_daemon >/dev/null && [ $i -lt 50 ]; do sleep 0.1; i=$((i+1)); done' || true  # wait for exit: cp onto a running binary fails 'Text file busy' (2026-12-08)
adb shell "cp /data/local/tmp/s2_sdr_daemon.$1 /data/local/tmp/s2_sdr_daemon && chmod 755 /data/local/tmp/s2_sdr_daemon"
cd "${OPENDJI:?set OPENDJI to your OpenDJI checkout}" && python3 sdr/s2_ap_bringup.py $BR
# fresh analog.cmd per daemon start: the daemon reads only the first 16 KB of it (static cbuf[16384]); once the history grew past that
# (found 2026-12-08 03:05 at 19970 B) every new command was silently ignored. Old history kept as analog.cmd.<date>.
adb shell 'd=/data/local/tmp/odji; [ -s $d/analog.cmd ] && mv $d/analog.cmd $d/analog.cmd.$(date +%Y%m%d-%H%M%S); touch $d/analog.cmd'
adb shell 'nohup /data/local/tmp/s2_sdr_daemon --daemon >/data/local/tmp/odji/sdr-daemon.log 2>&1 </dev/null &'
sleep 3
adb shell 'echo "set-mode analog band D ch 7 freq 5584" >> /data/local/tmp/odji/analog.cmd'
sleep 3
if [ -n "$STD" ]; then adb shell 'echo "set-demod radio" >> /data/local/tmp/odji/analog.cmd'; sleep 1
  for c in "set-presend 1" "set-sleep 0" "set-window 30" "set-workers 2" "set-gate 0"; do adb shell "echo '$c' >> /data/local/tmp/odji/analog.cmd"; sleep 1; done;
  # fix the antenna diversity picked (stops the per-pass diversity probe): 14 -> 20 seq/s live 2026-12-08
  if [ "${1#fix25}" != "$1" ] || [ "${1#fix26}" != "$1" ]; then AM=${AMASK:-0x04}; adb shell "echo 'set-amask $AM' >> /data/local/tmp/odji/analog.cmd"; echo "antenna mask: $AM (owner 12-08 07:34: standard = ANT2 fixed; AMASK=0 = AUTO4)"; else
  sleep 3; A=$(adb exec-out "head -c 29 /data/local/tmp/odji/sdr-canvas.bin" | od -An -tu1 -j28 -N1 | tr -d " "); [ "$A" = 0 ] && A=1; [ -n "$A" ] && adb shell "echo 'set-antenna $A' >> /data/local/tmp/odji/analog.cmd" && echo "antenna fixed: $A"; fi; fi  # byte 28 = ant_sel (0 = auto), not the diversity pick; auto costs ~25% fps (16-17 vs 22-24/s, 12-08 03:19); 1 = tonight's every pick
adb shell 'pgrep -a s2_sdr_daemon; sha256sum /data/local/tmp/s2_sdr_daemon'
