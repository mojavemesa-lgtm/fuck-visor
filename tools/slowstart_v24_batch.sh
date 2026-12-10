#!/bin/bash
# slowstart_v24_batch.sh OUTDIR N [WAIT_S] - N full v2.4 start-ups (tools/swap_daemon.sh v2.4, guard v24 + picker as set in tools/slowstart.conf), transmitter ON.
# After each start it waits WAIT_S seconds (default 15; GUARD: only so the picker has time to show a trigger) and saves the new lines of
# /data/local/tmp/slowstart.log and /data/local/tmp/picker.log -> OUTDIR/results.txt. Does NOT restore any version at the end (goggles stay on v2.4).
T=$(dirname "$(readlink -f "$0")"); R=$T/..; OUT=$1; N=$2; W=${3:-15}; mkdir -p "$OUT"
python3 -I $T/txoff_esp.py start > $OUT/esp_start.txt 2>&1
for i in $(seq 1 $N); do
  n0=$(adb shell 'wc -l < /data/local/tmp/slowstart.log' | tr -d '\r ')
  p0=$(adb shell 'wc -l < /data/local/tmp/picker.log 2>/dev/null || echo 0' | tr -d '\r ')
  s=$(date +%s)
  (cd "$R" && tools/swap_daemon.sh v2.4) > $OUT/s$i.swap.txt 2>&1; rc=$?
  sleep "$W"
  { echo "== start $i rc=$rc wall_s=$(( $(date +%s)-s ))"; grep -E "^EARLY|SLOWSTART:" $OUT/s$i.swap.txt
    adb shell "tail -n +$((n0+1)) /data/local/tmp/slowstart.log" | tr -d '\r' | sed 's/^/LOG /'
    adb shell "tail -n +$((p0+1)) /data/local/tmp/picker.log 2>/dev/null" | tr -d '\r' | sed 's/^/PICKER /'; } | tee -a $OUT/results.txt
done
