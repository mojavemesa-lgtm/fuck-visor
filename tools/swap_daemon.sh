#!/bin/bash
# usage: OPENDJI=/path/to/OpenDJI swap_daemon.sh DAEMON_FILE_NAME_SUFFIX
# Swap the goggles' SDR daemon for /data/local/tmp/s2_sdr_daemon.<suffix> (pushed earlier with adb push), redo the Sparrow2 bring-up
# (needed after every daemon kill), start the daemon and tune D7 5584 MHz analog. Read decoder/README.md and notes/reproduce.md first.
set -e
: "${OPENDJI:?set OPENDJI to your OpenDJI checkout}"
adb shell pkill -x s2_sdr_daemon || true
adb shell "cp /data/local/tmp/s2_sdr_daemon.$1 /data/local/tmp/s2_sdr_daemon && chmod 755 /data/local/tmp/s2_sdr_daemon"
cd "$OPENDJI" && python3 sdr/s2_ap_bringup.py
adb shell 'nohup /data/local/tmp/s2_sdr_daemon --daemon >/data/local/tmp/odji/sdr-daemon.log 2>&1 </dev/null &'
sleep 3
adb shell 'echo "set-mode analog band D ch 7 freq 5584" >> /data/local/tmp/odji/analog.cmd'
sleep 3
adb shell 'pgrep -a s2_sdr_daemon; sha256sum /data/local/tmp/s2_sdr_daemon'
