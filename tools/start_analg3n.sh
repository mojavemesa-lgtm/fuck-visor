#!/bin/bash
# start_analg3n.sh [bridge]  -- make AnalG3N v9.1 (GPL-3.0+, upstream checkout 2365b05) the live analog decoder on
# the owner own Goggles 3 (receive only; all RF state is RAM and goes away on a power cycle). Same flow as ours: stop picker + our daemon,
# push their files, hook the receiver (rf_switch revert = clean state), start daemon, tune 5584 MHz, start the sender (goggles-stream) on it.
#   (2026-12-10: default daemon bin/s2_sdr_daemon = flywheel build md5 8f096db1 (field-start windows, tools/analg3n_bridge/flywheel.patch); previous bin/s2_sdr_daemon.1f7accf8 (sat1, random-phase windows), bin/s2_sdr_daemon.729c60c9)
#   default : picture is read straight from their shared memory by odji_canvas_tx -s (futex wait, no copy process; marker $O/stream.src makes the stream service + goggles_snap use it)
#   bridge  : old way, shm2canvas copies it to sdr-canvas.bin (+0.58 core); fallback only.
# UNDO to ours: restore the 4 backup files, then tools/swap_daemon.sh v2.4 (see the private command notes (not published) "AnalG3N").  Reboot-safe: everything is re-pushed.
set -e
B=$(dirname "$(readlink -f "$0")")/analg3n_bridge/bin; G=/data/local/tmp; O=$G/odji; MODE=${1:-direct}
adb shell "[ -d $G/ours-bak-1210 ]" || { echo "ABORT: no backup dir $G/ours-bak-1210 on goggles"; exit 1; }
adb shell "sh $G/antpicker_g.sh off" || true     # picker off (ours; exits if none)
adb shell "pkill -f [s]hm2canvas; rm -f $O/stream.src" || true
adb shell "pkill -f [s]2_sdr_daemon" || true
sleep 1
adb shell "rm -rf $O/tmp-*; mkdir -p $O"
for f in s2_sdr_daemon s2_usb3_ctl die_probe shm2canvas; do SRC=$B/$f; [ $f = s2_sdr_daemon ] && SRC=${DAEMON:-$B/s2_sdr_daemon}; adb push "$SRC" $G/$f >/dev/null; adb shell "chmod 755 $G/$f"; done
adb push "$B/s2_ap_hook_g3.bin" $O/ >/dev/null; adb push "$B/s2_rf_switch.sh" $O/ >/dev/null; adb shell "chmod 755 $O/s2_rf_switch.sh"
adb shell "sh $O/s2_rf_switch.sh revert 2>&1 | tail -3"
adb shell ": > $O/sdr-daemon.log; setsid nohup $G/s2_sdr_daemon --daemon > $O/sdr-daemon.log 2>&1 < /dev/null &"
sleep 3
adb shell "echo set-mode analog freq 5584 >> $O/analog.cmd"
# stream.src = marker read by the stream service + goggles_snap: present -> odji_canvas_tx -s <shm path> (direct); absent -> canvas file
if [ "$MODE" = bridge ]; then
  adb shell "rm -f $O/stream.src; setsid nohup $G/shm2canvas $O/sdr-canvas.bin > $O/bridge.log 2>&1 < /dev/null &"
else
  adb shell "echo $O/tmp-sdr-shm.bin > $O/stream.src"
fi
sleep 1
adb shell "ps -A | grep -E \"s2_sdr|shm2c\""
