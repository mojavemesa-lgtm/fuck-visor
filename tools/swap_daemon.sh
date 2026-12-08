#!/bin/bash
# usage: swap_daemon.sh [--onradio] fix3|fix4|...|fix9 ; swaps goggles daemon, re-runs bring-up, starts daemon at D7 5584
#   NO ARGUMENTS = the STANDARD (since 2026-12-08 01:56): fix14 + set-gate 0 (~22 fps live vs fix11 ~11; fix11 has no set-gate, notes/radio-gate.md). Was (12-07 23:35): fix11 + on-radio hook + radio demod, presend 1, sleep 0, window 30,
#   workers 2 (seemed smoother; locked frames 74% -> 87-89% vs workers 1, notes/fix11.md). Before: fix9 (22:42).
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
  fix28*) export ODJI_HOOK=m7fast; BR=--onradio; echo "hook blob: m7fast (fix28 pair)";;
  fix29*) export ODJI_HOOK=pairpick; BR=--onradio; echo "hook blob: pairpick (fix29 pair)";;
  fix30*) export ODJI_HOOK=m7pick; BR=--onradio; echo "hook blob: m7pick (fix30 pair)";;
  fix25*|fix26*|fix27*) export ODJI_HOOK=ant4; BR=--onradio; echo "hook blob: ant4 (fix25 pair)";;
  *) if [ "$ODJI_HOOK" = ant4 ]; then echo "ODJI_HOOK=ant4 ignored: $1 needs the old onradio blob"; unset ODJI_HOOK; fi;;
esac
# 2026-12-08 fix28: push the local build if the goggles' copy differs (fix28 was never pushed by this script -> "cp: bad ..." fail)
L=$(dirname "$0")/../bin/s2_sdr_daemon.$1
if [ -f "$L" ]; then H=$(sha256sum "$L" | cut -c1-64); R=$(adb shell "sha256sum /data/local/tmp/s2_sdr_daemon.$1 2>/dev/null" | cut -c1-64)
  if [ "$H" != "$R" ]; then adb push "$L" /data/local/tmp/s2_sdr_daemon.$1 >/dev/null && echo "pushed bin/s2_sdr_daemon.$1 (${H:0:8}; goggles had ${R:0:8})"; fi; fi
adb shell 'pkill -x s2_sdr_daemon; i=0; while pidof s2_sdr_daemon >/dev/null && [ $i -lt 50 ]; do sleep 0.1; i=$((i+1)); done' || true  # wait for exit: cp onto a running binary fails 'Text file busy' (2026-12-08)
adb shell "cp /data/local/tmp/s2_sdr_daemon.$1 /data/local/tmp/s2_sdr_daemon && chmod 755 /data/local/tmp/s2_sdr_daemon"
cd "${OPENDJI:?set OPENDJI to your OpenDJI checkout}" && python3 sdr/s2_ap_bringup.py $BR
# fresh analog.cmd per daemon start: the daemon reads only the first 16 KB of it (static cbuf[16384]); once the history grew past that
# (found 2026-12-08 03:05 at 19970 B) every new command was silently ignored. Old history kept as analog.cmd.<date>.
adb shell 'd=/data/local/tmp/odji; [ -s $d/analog.cmd ] && mv $d/analog.cmd $d/analog.cmd.$(date +%Y%m%d-%H%M%S); touch $d/analog.cmd'
adb shell 'nohup /data/local/tmp/s2_sdr_daemon --daemon >/data/local/tmp/odji/sdr-daemon.log 2>&1 </dev/null &'
sleep 3
# 2026-12-08 09:45: the antenna mask goes in WITH set-mode. The daemon starts in AUTO4 (no override) and skips any analog.cmd lines
# present at its start, so set-amask sent ~12 s later (after the settings below) left AUTO4 free to switch masks in the first
# seconds of capture (peek: 'auto4 switch 0x04->0x08' 4 s after a fix28 start, 09:0x). AMASK=0 still asks for AUTO4.
AM=; if [ -n "$STD" ]; then case "$1" in fix2[5-9]*|fix3[0-9]*) AM=${AMASK:-0x04};; esac; fi
if [ -n "$AM" ]; then adb shell "printf 'set-amask $AM\\nset-mode analog band D ch 7 freq 5584\\n' >> /data/local/tmp/odji/analog.cmd"; echo "antenna mask: $AM sent with set-mode (owner 12-08 07:34: standard = ANT2 fixed; AMASK=0 = AUTO4)"
else adb shell 'echo "set-mode analog band D ch 7 freq 5584" >> /data/local/tmp/odji/analog.cmd'; fi
sleep 3
if [ -n "$STD" ]; then adb shell 'echo "set-demod radio" >> /data/local/tmp/odji/analog.cmd'; sleep 1
  for c in "set-presend 1" "set-sleep 0" "set-window 30" "set-workers 2" "set-gate 0"; do adb shell "echo '$c' >> /data/local/tmp/odji/analog.cmd"; sleep 1; done;
  # fix the antenna diversity picked (stops the per-pass diversity probe): 14 -> 20 seq/s live 2026-12-08
  if [ "${1#fix25}" != "$1" ] || [ "${1#fix26}" != "$1" ] || [ "${1#fix27}" != "$1" ] || [ "${1#fix28}" != "$1" ] || [ "${1#fix29}" != "$1" ] || [ "${1#fix30}" != "$1" ]; then AM=${AMASK:-0x04}; adb shell "echo 'set-amask $AM' >> /data/local/tmp/odji/analog.cmd"; echo "antenna mask: $AM (owner 12-08 07:34: standard = ANT2 fixed; AMASK=0 = AUTO4)"; else
  sleep 3; A=$(adb exec-out "head -c 29 /data/local/tmp/odji/sdr-canvas.bin" | od -An -tu1 -j28 -N1 | tr -d " "); [ "$A" = 0 ] && A=1; [ -n "$A" ] && adb shell "echo 'set-antenna $A' >> /data/local/tmp/odji/analog.cmd" && echo "antenna fixed: $A"; fi; fi  # byte 28 = ant_sel (0 = auto), not the diversity pick; auto costs ~25% fps (16-17 vs 22-24/s, 12-08 03:19); 1 = tonight's every pick
adb shell 'pgrep -a s2_sdr_daemon; sha256sum /data/local/tmp/s2_sdr_daemon'
