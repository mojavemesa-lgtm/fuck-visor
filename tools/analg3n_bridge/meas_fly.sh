#!/bin/bash
# meas.sh LABEL [SECS] : run shmstat on goggles (SECS), pull, bar_an; CPU snapshots of daemon around the middle
L=$1; S=${2:-60}; D=<scratch>/analg3n-fly; C=<scratch>/cpu-apply
adb push ~/free-visor/tools/analg3n_bridge/bin/shmstat /data/local/tmp/shmstat >/dev/null; adb shell chmod 755 /data/local/tmp/shmstat
( sleep 5; bash $C/snaps.sh $D/${L}_sd 2 40 ) &
adb shell "/data/local/tmp/shmstat /data/local/tmp/fly_$L.bin $S" | tail -3
wait
adb pull /data/local/tmp/fly_$L.bin $D/$L.bin >/dev/null
python3 ~/free-visor/tools/analg3n_bridge/bar_an.py $D/$L.bin
python3 $C/schedacct.py 6 $D/${L}_sd_1.txt $D/${L}_sd_2.txt 2>&1 | grep -i -E "sdr|canvas|cpu|total" | head -8
