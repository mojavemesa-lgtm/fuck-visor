#!/bin/bash
# restore_v26.sh  -- put the goggles back to standard v2.6 (AnalG3N whole stack + our colour/saturation/flywheel fixes,
# direct shm stream). Receive only; all goggles state is RAM and goes away on a power cycle. Details: bin/standards/v2.6/README.md
# Steps: (1) check every pinned file in bin/standards/v2.6 against MD5SUMS, (2) copy the pinned files to where tools/start_analg3n.sh
# and the stream service read them (only if different), (3) push the sender if the goggles copy differs,
# (4) run tools/start_analg3n.sh (stops picker + our daemon, pushes their files, hooks receiver, starts daemon, tunes 5584 MHz).
# DRYRUN=1 tools/restore_v26.sh prints every action and changes nothing (no cp, no adb write, no start).
set -e
T=$(dirname "$(readlink -f "$0")"); R=$T/..; V=$R/bin/standards/v2.6; BR=$T/analg3n_bridge/bin
run(){ if [ -n "$DRYRUN" ]; then echo "DRYRUN: $*"; else "$@"; fi; }
(cd "$V" && md5sum -c --quiet MD5SUMS) || { echo "ABORT: pinned v2.6 files do not match MD5SUMS"; exit 1; }
echo "v2.6 pinned files OK ($(wc -l < "$V/MD5SUMS") files)"
put(){ # put SRC DST : copy only when md5 differs
  if [ "$(md5sum < "$1" | cut -c1-32)" != "$(md5sum < "$2" 2>/dev/null | cut -c1-32)" ]; then run cp -p "$2" "$2.bak-pre-v26" 2>/dev/null || true; run cp -p "$1" "$2"; else echo "same: $2"; fi; }
for f in s2_sdr_daemon s2_usb3_ctl die_probe shm2canvas s2_ap_hook_g3.bin s2_rf_switch.sh; do put "$V/$f" "$BR/$f"; done
put "$V/start_analg3n.sh" "$T/start_analg3n.sh"
put "$V/odji_canvas_tx" "$T/canvas_tx/odji_canvas_tx"; put "$V/odji_canvas_tx.c" "$T/canvas_tx/odji_canvas_tx.c"
for f in goggles_snap goggles_stream.py live_view.py goggles-stream.service; do put "$V/$f" "$T/$f"; done
LIVE=$(adb shell "md5sum /data/local/tmp/odji_canvas_tx 2>/dev/null" | cut -c1-32)
WANT=$(md5sum < "$V/odji_canvas_tx" | cut -c1-32)
if [ "$LIVE" != "$WANT" ]; then
  echo "sender on goggles ($LIVE) differs from v2.6 ($WANT): push it (running copy is removed first, the stream service restarts it)"
  run adb shell "cp /data/local/tmp/odji_canvas_tx /data/local/tmp/odji_canvas_tx.bak-pre-v26; rm -f /data/local/tmp/odji_canvas_tx"
  run adb push "$V/odji_canvas_tx" /data/local/tmp/odji_canvas_tx; run adb shell chmod 755 /data/local/tmp/odji_canvas_tx
else echo "sender on goggles already v2.6"; fi
run "$T/start_analg3n.sh"
run systemctl --user restart goggles-stream
echo "next: check pictures/s ~58 and bars (tools/goggles_snap); expected daemon md5 8f096db1b76d67120e8723220188a621"
