# Raw (near-raw YUV) picture stream over the USB serial port - progress (2026-12-10)

Context: the owner own Goggles 3; send the decoded analog picture to the owner PC as planar YUV (no JPEG on the goggles) to keep the decoder CPU free. Receive-only on the PC, nothing leaves the owner machines.

## Done (step 1+2, code)
- Sender record CTY1 (tools/canvas_tx/odji_canvas_tx.c header comment): option -y 42 (chroma 1/4 horizontal x 1/2 vertical = 160x180, 288,000 B/picture = 16.7 MB/s at 58/s = 80 % of the 21 MB/s ACM ceiling); -y 44 = 259,200 B; -y 41. Converter: tools/canvas_tx/yuv_neon.c (NEON; separate object, build.sh compiles both). Converts straight from the shm slot, torn-read checked.
- Converter speed on the goggles (test canvas, -f -n 1000, daemon running): 4x2 1.0 ms/picture, 4x4 0.87 ms, 4x1 1.3 ms. First version read cy source rows in parallel and ran 2.1-3.0 ms (cache streams), fixed by one-row-at-a-time sums.
- Quality: PSNR vs the lossless canvas on a noisy test pattern: 4x2 34.8 dB, 4x4 33.3 dB; JPEG q90 (what we send now) 35.4 dB at 35 KB, q50 32.5 dB.
- PC: tools/yuv_rec.py (decode, OpenCV YCrCb, bilinear chroma), live_view.py + goggles_snap (--stream reads /dev/shm/goggles_latest.rec) + goggles_stream.py (CTY1, GOGGLES_RAW=1 opt-in env, GOGGLES_RAW_CHROMA, rx-stats line every 10 s, bad records counted+logged then reconnect).
- Backup of the live sender on the goggles: /data/local/tmp/odji_canvas_tx.bak-20261210-pre-rawyuv (md5 73a90bb0...); the live binary /data/local/tmp/odji_canvas_tx is NOT replaced yet; test binary = /data/local/tmp/odji_canvas_tx_raw. Old binary also in git history (tools/canvas_tx/odji_canvas_tx at ee2a319).
- Link at 07:06: DJI Goggles3 on PC bus 5 port 2, cdc_acm, 480M (USB 2). tty /dev/ttyACM0 (udev ID_VENDOR=DJI), /dev/serial/by-id/usb-DJI_Goggles3-*-if00. ttyACM1 = Espressif, untouched.

## Next
- step 3 measurements (a JPEG 4/s, b raw, c no sender), PNG to phone:~/analgv/raw-stream.png, the private command notes (not published) switch + undo, leave default JPEG running.

## Measurements (60 s windows back to back, 07:08-07:14, USB 2 480M, DJI tty /dev/ttyACM0 by udev ID_VENDOR=DJI; scripts/raw output in <scratch>/raw-stream/{measure.py,a-jpeg.txt,b-raw.txt,c-none.txt})
| | (a) JPEG 4/s | (b) raw -y 42 every commit | (c) no sender |
| pictures/s received on PC | 4.0 | 51.7 | 0 |
| decoder commits/s (shm seq delta) | 51.5 | 52.8 | 52.7 |
| sender CPU on goggles | 7.4 % of a core (user 6.9, sys 0.5) | 34.4 % (user 4.2, sys 30.2; 15.9k ctx switches/s) | - |
| kernel threads | irq/13-dwc3 not in top | irq/13-dwc3 0.29 core, xhci irq 0.12 | xhci irq 0.13 |
| link MB/s | 0.13 | 14.9 (288 KB x 51.7) | 0 |
| bad records | 0 | 0 | - |
| PC goggles_stream CPU | 0.4 % | 14.6 % | - |
Targets: pictures >= 55/s NOT met (51.7 = every commit the decoder made, the decoder itself ran 52.8/s, not 58); decoder loses <= 2 commits/s MET (raw costs 0, JPEG 4/s costs 1.2); sender <= 10 % NOT met (34 %, almost all kernel tty write time: the converter is 1.0 ms = 5 %).
Why sender CPU is high: sys 30 % + irq/13-dwc3 29 % for 15 MB/s through the ttyGS0 write path (many small gadget buffers, 16k switches/s). Next route if the owner wants it lower: bigger gadget tty buffers is not ours to change; try a vendor-specific bulk endpoint / adb exec-out comparison, or lower rate (e.g. -p 40 = 25/s, or -y 44), or LZ4 the Y plane (halves bytes, +2 ms CPU). Not tried (stopped at the wrap-up).
PNG: phone:~/analgv/raw-stream.png (640x360 from the raw route; compare PSNR above).
## State at the end
Live = default JPEG 4/s on serial (service restarted without GOGGLES_RAW; sender cmdline -p 250 -q 90 -s ...). The live goggles binary is the NEW odji_canvas_tx (md5 b80dfeb5, supports all old modes; JPEG path verified in run a); backup of the old one at /data/local/tmp/odji_canvas_tx.bak-20261210-pre-rawyuv (md5 73a90bb0). No cable/speed change seen, so no dd throughput re-run.
