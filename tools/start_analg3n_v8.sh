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
# v8 = test 16 is the DEFAULT stack (owner 2026-12-11; files + MD5SUMS in bin/standards/v8). Used only when none of DAEMON/RFSW/APHOOK/CPHOOK is set,
# so every older caller that names its own files (DAEMON=bin/s2_sdr_daemon.flyB ...) behaves as before.
# FALLBACK=v7 = previous standard (bin/standards/v7, test 15); FALLBACK=flyB = v6 (flyB daemon, no CP hook).
# DRYRUN=1 prints the resolved files + md5 and stops before any adb call.
R=$(dirname "$(readlink -f "$0")")/..
if [ -z "${DAEMON:-}${RFSW:-}${APHOOK:-}${CPHOOK:-}" ]; then
  if [ "${FALLBACK:-}" = flyB ]; then DAEMON=$R/bin/s2_sdr_daemon.flyB; echo "stack: FALLBACK v6 (flyB), no CP hook"
  else if [ "${FALLBACK:-}" = v7 ]; then SV=v7; SL="FALLBACK v7 (test 15)"; else SV=v8; SL="v8 (test 16)"; fi
    V=$R/bin/standards/$SV
    (cd "$V" && md5sum -c --quiet MD5SUMS) || { echo "ABORT: bin/standards/$SV md5 mismatch"; exit 1; }
    DAEMON=$V/s2_sdr_daemon; RFSW=$V/s2_rf_switch.test1.sh; APHOOK=$V/s2_ap_hook_g3.bin; CPHOOK=$V/s2_cp_hook_g3.bin; echo "stack: $SL"; fi
fi
if [ "${DRYRUN:-}" = 1 ]; then for v in DAEMON RFSW APHOOK CPHOOK; do eval "f=\${$v:-}"; [ -n "$f" ] && echo "  $v = $f  $(md5sum < "$f" | cut -c1-32)" || echo "  $v = (default in analg3n_bridge/bin, CP hook removed from goggles)"; done; exit 0; fi
adb shell "[ -d $G/ours-bak-1210 ]" || { echo "ABORT: no backup dir $G/ours-bak-1210 on goggles"; exit 1; }
adb shell "sh $G/antpicker_g.sh off" || true     # picker off (ours; exits if none)
adb shell "pkill -f [s]hm2canvas; rm -f $O/stream.src" || true
adb shell "pkill -f [s]2_sdr_daemon" || true
sleep 1
adb shell "rm -rf $O/tmp-*; mkdir -p $O"
for f in s2_sdr_daemon s2_usb3_ctl die_probe shm2canvas; do SRC=$B/$f; [ $f = s2_sdr_daemon ] && SRC=${DAEMON:-$B/s2_sdr_daemon}; adb push "$SRC" $G/$f >/dev/null; adb shell "chmod 755 $G/$f"; done
# APHOOK/CPHOOK (2026-12-11, test 1 = CP offload): CP hook bin is only used by a script with the CP block; removed otherwise so nothing stale lingers
adb push "${APHOOK:-$B/s2_ap_hook_g3.bin}" $O/s2_ap_hook_g3.bin >/dev/null; if [ -n "$CPHOOK" ]; then adb push "$CPHOOK" $O/s2_cp_hook_g3.bin >/dev/null; else adb shell "rm -f $O/s2_cp_hook_g3.bin"; fi; adb push "${RFSW:-$B/s2_rf_switch.sh}" $O/s2_rf_switch.sh >/dev/null; adb shell "chmod 755 $O/s2_rf_switch.sh"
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
