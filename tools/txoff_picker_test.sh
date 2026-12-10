#!/bin/bash
# txoff_picker_test.sh OUTDIR CYCLES [OFF_MIN OFF_MAX] - transmitter-off cycles while the v2.4 picker runs on the goggles (bench test, own test transmitter).
# Each cycle: tx off for OFF_S seconds (random between OFF_MIN..OFF_MAX, default 5..10), tx on, then RECOV seconds of watching. A 1 s sampler prints
# "<time> frames locked sig" from analog.status the whole time -> OUTDIR/lock.raw; new picker.log lines -> OUTDIR/picker.txt; events -> OUTDIR/events.txt.
# GUARD: RECOV=20 s is only the observation time, not a limit on anything.
T=$(dirname "$(readlink -f "$0")"); OUT=$1; C=$2; MIN=${3:-5}; MAX=${4:-10}; RECOV=20; mkdir -p "$OUT"
p0=$(adb shell 'wc -l < /data/local/tmp/picker.log' | tr -d '\r ')
( while :; do l=$(adb shell 'grep -E "^(demod_radio_frames|demod_radio_locked|signal_db)=" /data/local/tmp/odji/analog.status' 2>/dev/null | tr -d '\r' | awk -F= '{v[$1]=$2} END{print v["demod_radio_frames"],v["demod_radio_locked"],v["signal_db"]}')
   echo "$(date +%H:%M:%S) $l"; sleep 1; done ) > $OUT/lock.raw &
SP=$!
ev(){ echo "$(date +%H:%M:%S) $*" | tee -a $OUT/events.txt; }
sleep 5
for i in $(seq 1 $C); do
  off=$(( MIN + RANDOM % (MAX-MIN+1) ))
  ev "cycle $i: tx OFF for ${off}s"; python3 -I $T/txoff_esp.py stop >> $OUT/esp.txt 2>&1; sleep $off
  ev "cycle $i: tx ON"; python3 -I $T/txoff_esp.py start >> $OUT/esp.txt 2>&1; sleep $RECOV
done
kill $SP 2>/dev/null; wait $SP 2>/dev/null
adb shell "tail -n +$((p0+1)) /data/local/tmp/picker.log" | tr -d '\r' > $OUT/picker.txt
ev "done"
