#!/bin/bash
# usage: swap_daemon.sh [--onradio] fix3|fix4|...|fix9 ; swaps goggles daemon, re-runs bring-up, starts daemon at D7 5584
#   NO ARGUMENTS = the STANDARD (since 2026-12-07 22:42): fix9 + on-radio hook + "set-demod radio" (10.4 vs 6.0 seq/s live).
#   --onradio : bring-up pushes the on-radio-demod hook blob (s2_ap_hook_g3.onradio.bin, needed for fix9 "set-demod radio").
#               Default (no flag): old hook blob, unchanged behaviour.
set -e
if [ $# -eq 0 ]; then set -- --onradio fix9; STD=1; fi
BR=
if [ "$1" = "--onradio" ]; then BR=--onradio; shift; fi
adb shell pkill -x s2_sdr_daemon || true
adb shell "cp /data/local/tmp/s2_sdr_daemon.$1 /data/local/tmp/s2_sdr_daemon && chmod 755 /data/local/tmp/s2_sdr_daemon"
cd "${OPENDJI:?set OPENDJI to your OpenDJI checkout}" && python3 sdr/s2_ap_bringup.py $BR
adb shell 'nohup /data/local/tmp/s2_sdr_daemon --daemon >/data/local/tmp/odji/sdr-daemon.log 2>&1 </dev/null &'
sleep 3
adb shell 'echo "set-mode analog band D ch 7 freq 5584" >> /data/local/tmp/odji/analog.cmd'
sleep 3
if [ -n "$STD" ]; then adb shell 'echo "set-demod radio" >> /data/local/tmp/odji/analog.cmd'; sleep 2; fi
adb shell 'pgrep -a s2_sdr_daemon; sha256sum /data/local/tmp/s2_sdr_daemon'
