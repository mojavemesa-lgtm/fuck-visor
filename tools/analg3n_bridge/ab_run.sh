#!/bin/bash
# ab_run.sh LABEL SECS : same-sampler for ours and theirs. 1 s samples on the goggles (one adb shell):
# epoch seq w9 w10 frames locked ; plus CPU snapshots (snaps.sh 6 x 10 s, from t=40 s) and a PNG at t=100 s.
L=$1; S=${2:-180}; R=<scratch>/analg3n-live/runs; mkdir -p $R
( sleep 40; <scratch>/cpu-apply/snaps.sh $R/$L.snap 6 10 ) &
( sleep 100; ~/free-visor/tools/goggles_snap <scratch>/analg3n-live/png/$L.png > $R/$L.snapinfo 2>&1 ) &
adb shell "C=/data/local/tmp/odji/sdr-canvas.bin; i=0; while [ \$i -lt $S ]; do set -- \$(od -An -tu4 -j12 -N4 \$C) \$(od -An -tu4 -j36 -N8 \$C); fr=\$(grep -m1 ^demod_radio_frames= /data/local/tmp/odji/analog.status); lk=\$(grep -m1 ^demod_radio_locked= /data/local/tmp/odji/analog.status); echo \$(date +%s) \$1 \$2 \$3 \$fr \$lk; i=\$((i+1)); sleep 1; done" | tr -d "\r" > $R/$L.samples
wait
echo done $L
