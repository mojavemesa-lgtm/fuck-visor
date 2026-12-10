# v2.5 (2026-12-10)
= v2.4 radio/daemon side (unchanged: fix33b daemon + ov hook + slow-start guard + antenna picker)
+ always-on goggles->PC stream: video + status data together (STA1 ~1/s, logs/stream/status-YYYYMMDD.log), runs whether or not the viewer is open
+ JPEG pictures (CTJ1, q90, 4/s, ~85 KB each): stream costs the daemon ~1.6 pics/s (33.2 vs 34.8), was 2.3 with LZ4
+ tools/goggles_snap: lossless PNG snapshot
Goggles sender md5 1d9fae9657f62dfd74a7e11080c4f6c1 (/data/local/tmp/odji_canvas_tx)
Undo to v2.4 stream-less: systemctl --user disable --now goggles-stream; adb shell "cp /data/local/tmp/odji_canvas_tx.bak-20261210 /data/local/tmp/odji_canvas_tx"
Undo JPEG only: GOGGLES_JPEG_Q=0 in the service (old LZ4 records).
Details: research/stream-data-1210.md, research/stream-jpeg-1210.md
Note: the "v2.5 logger" (g3log_g.sh, research/logger-v25-1209.md) was superseded by this stream and is NOT part of v2.5.
