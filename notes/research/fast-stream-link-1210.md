# Fastest, cheapest-on-CPU goggles -> PC data path over the USB cable (research only, 2026-12-10)

Context: the owner's own Goggles 3 (fw 01.00.1600, adb root, u:r:su:s0). Receive-only data stream to the PC for our own analog-video viewer; nothing leaves the owner's machines. Research only: read-only reads on the goggles (adb shell) and the PC (lsusb, sysfs), web reading. Nothing on the goggles was changed. One small PC-side side effect: I ran `stty -F /dev/ttyACM0 raw -echo` on the PC (a runtime tty setting only, no data sent; the stream tool sets raw anyway; it resets on replug). That was a write, not a read; disclosed.

## 0. Link speed (measured now)
- PC `lsusb -t`: goggles = bus 5 port 3, `480M` (USB 2 high speed), cdc_acm (if0/1) + usbfs (if2 = adb). sysfs 5-3/speed=480, version 2.10.
- NEW: the gadget's BOS descriptor (`lsusb -v -d 2ca3:0020`) holds a "SuperSpeed USB Device Capability, wSpeedsSupported 0x000f, can operate at SuperSpeed (5Gbps)". On the goggles /sys/class/udc/f9100000.usb maximum_speed = super-speed, current_speed = high-speed; DT node synopsys,dwc3, dr_mode otg, hsphy_interface utmi, no maximum-speed property. So controller + gadget are SS-capable but the link came up at HS. Cause NOT KNOWN: the PC port/cable lacking SS lanes (PC has a 5000M root hub on bus 6 for the same ports), or the goggles' external USB-C having no SS wiring. dwc3 debugfs: Permission denied. The earlier "goggles port is USB 2 only" was inferred from HS descriptors, not proven. Only test: a known USB 3 cable into a blue PC port with the owner present (bus 6 would show 5000M). Do not try while away.
- Goggles kernel 5.4.123-rt59 PREEMPT_RT, aarch64.

## 1. USB ACM gadget (u_serial / f_acm)
- https://raw.githubusercontent.com/torvalds/linux/v5.4/drivers/usb/gadget/function/u_serial.c (same constants in master L101-102): `QUEUE_SIZE 16`, `WRITE_BUF_SIZE 8192` (TX kfifo); every request buffer = `ep->maxpacket` (gs_alloc_requests -> gs_alloc_req(ep, ep->maxpacket)); TX `gs_send_packet(port, req->buf, in->maxpacket)`; RX `req->length = out->maxpacket`. At HS maxpacket = 512: at most 16 x 512 B = 8 KB in flight per direction, one USB request per 512 B (~41,000/s at 21 MB/s). RX goes via a delayed workqueue (gs_rx_push -> tty_insert_flip_string -> tty_flip_buffer_push). No low_latency in v5.4. Path = tty write -> kfifo -> request (one extra copy + tty locks). No module parameter/sysfs knob: sizes are compile-time. Runtime tuning = only termios (raw, no echo, no flow control) and big write()s (>= 8 KB).
- PC side https://raw.githubusercontent.com/torvalds/linux/v5.4/drivers/usb/class/cdc-acm.c L1305-1308: `readsize = maxp * 2` (1024 B per read URB at HS), `writesize = maxp * 20`; ACM_NW = ACM_NR = 16 (cdc-acm.h:63-64). So PC takes ~21,000 URB completions/s at 21 MB/s then tty flip buffer -> read(). PC CPU only. No cdc_acm module parameters on the PC.
- Numbers: ours 212,942,848 B in ~10 s = ~21 MB/s (usb-channel-1210.md L48-50). USB 2 HS bulk ceiling ~35-40 MB/s (about 320 Mbit/s sustainable; https://www.wasilzafar.com/pages/series/usb-dev/usb-dev-part13-performance.html puts CDC 25-38, vendor bulk 35-42 MB/s). adb pull on a phone: 34.7-40.7 MB/s on USB 2 (kapshytar/adb-turbo README table, below). So ACM at 21 MB/s is ~55-60 % of the ceiling; the gap is 512 B requests + tty layer + 16-deep queue, not the cable. No published MB/s for ttyGS0 on dwc3 found (2 general searches).
- Goggles CPU for ACM: NOT MEASURED (usb-channel-1210.md; sender costs 0.3-2 % of a core more than on adb at 4 pic/s because of the tty write path, adbd's 2-11 % disappears). Measure: `dd if=/dev/zero of=/dev/ttyGS0 bs=64k` 10 s, read utime+stime of dd and irq/ksoftirqd ticks. Not run (it writes to the port).

## 2. adb throughput
- `adb pull` (sync RECV, 64 KB blocks): 34.7-40.7 MB/s on USB 2, 181-204 MB/s on USB 3; extra streams +12-24 % on USB 2; `adb forward` relay "not the bottleneck, 75-95 % of raw adb" (https://github.com/kapshytar/adb-turbo-s-t-m/blob/master/README.md).
- adb shell/exec-out streaming is slower by design (one WRTE in flight, wait for OKAY): Pixel 8a USB 2 ~11-12 MiB/s flat for 16 KB and 256 KB chunks (https://github.com/osservatorionessuno/libadb-android-bc/pull/5: "synchronous one-in-flight transfers + per-WRTE OKAY serialization, not buffer size or the PTY"). DragonBoard 410c (pocketboot's own Rust adbd): exec-out 10.1 MiB/s with 4 KiB WRTEs per pipe read -> 27.7-28.3 MiB/s with WRTEs sized to the 1 MiB max payload and a 1 MiB pipe (https://github.com/samcday/pocketboot/pull/33).
- Our goggles: exec-out dd zeros 11.7 MB/s with adbd at 64 % of a core = 54 ns/B (usb-cost-root-1210.md:19), the same ~11 MB/s class as the phone; short 0.9 MB canvas pulls ~4 MB/s because of the 33-83 ms process start (notes/live-view-speed.md).
- Tricks ranked: (a) `adb pull` of a file: best MB/s but a new sync session (~33 ms floor) per file, no fork of a shell; (b) `adb forward tcp:N tcp:M` + socket server in our sender (AnalG3N tools/g3_mirror.py does this, localhost port 5900): no shell/pty/4 KB pipe reads, but adbd still touches every byte (~55 ns/B kernel + per-packet cost); (c) newer adb / ADB_LIBUSB: no source benchmarks the backend; modern adb max payload is 1 MiB; goggles adbd version not checked. None cuts device CPU per byte much; keep adb as the control channel.

## 3. Other gadget functions on this goggles (no configfs write from us)
Read from /system/etc/init/init.e3t.usb.rc (190 lines) and /system/bin/setup_usb.sh:
- Functions created at boot in gadget g1: rndis.0, mass_storage.0, ffs.bulk, ffs.bulk4, ffs.bulk5, ffs.bulk6, ffs.bulk1, ffs.adb, acm.0, uvc.usb0. NO ncm, ecm, ffs.tgv.
- sys.usb.config values handled: `none`; `rndis,mass_storage,bulk,acm,adb` (STOCK; chosen by setup_usb.sh unless /data/wifi_factory exists, and that script has a typo `if [-f ...]` so it always takes this branch); `rndis,mass_storage,bulk,acm` (no adb); `acm,adb` ("for DJI wifi test", = now); `acm`; `uvc,adb` (idProduct 0x0021); `uvc`.
- Now: sys.usb.config = acm,adb, persist.sys.usb.config = adb; usb_bulk_raw (+_01,_04,_05,_06) services RUNNING (they own the DJI ffs.bulk* endpoints, not linked into the current config). rndis0 exists: a private /24 address, DOWN. Only lo + rndis0 in /sys/class/net.
- Options (all by `setprop sys.usb.config <value>`; whether our u:r:su:s0 may write it is NOT TESTED; the switch kills adbd's children):
  1. `rndis,mass_storage,bulk,acm,adb` (stock): RNDIS net 192.168.60.x (PC kernel rndis_host; what knpuma/goggle-3-liveview uses on Linux) AND acm AND adb stay. Plain TCP/UDP, no adbd in the data path. RNDIS gadget on dwc3: ~230 Mbit/s (iMX8, https://www.spinics.net/lists/linux-usb/msg255768.html) to 467 Mbit/s HS (ZynqMP, https://xilinx-wiki.atlassian.net/wiki/spaces/A/pages/18841729/DWC3+Xilinx+Linux+USB+driver) = 29-58 MB/s theory; on a 1.2 GHz A53 expect 10-25 MB/s and MORE CPU per byte than raw serial (IP stack, ksoftirqd). On THIS firmware fpv-wtf/dji-moonlight-gui README: stock RNDIS ~30 Mbit/s before packet loss (PC -> goggles), vs ~100 Mbit/s over the bulk function. No goggles -> PC RNDIS MB/s exists in any repo (Bruhkay/knpuma carry only 20 Mbit/s H.264). Likely needs the menu "OTG / liveview sharing" for DJI services to bring rndis0 up. Risk MEDIUM-HIGH while away: adb drops and re-enumerates, children killed, ttyACM index may change. Dead-man if ever tried: on the goggles `(sleep 60; setprop sys.usb.config acm,adb) &` before the switch.
  2. `uvc,adb`: goggles show as a UVC webcam (DJI's own use); picture must be fed by a V4L2 uvc gadget feeder (unknown which DJI process). HS isochronous max ~24.5 MB/s. Not a byte pipe. Skip.
  3. Any config without adb: NEVER while the owner is away.
  4. ffs.bulk*: owned by usb_bulk_raw; DJI protocol (tinkerglass docs/architecture.md:337); tinkerglass adds `ffs.tgv` from a DJI SELinux domain; we cannot (configfs and /dev/usb-ffs mkdir denied).
- Best existing FunctionFS bulk number on USB 2: tinkerglass mods/screencast/README.md:14, "about 170 to 190 Mbit/s" (21-24 MB/s) raw NV12; 720x540@30 = ~125 Mbit/s with ~30 ms delay. Same as our ACM 21 MB/s.

## 4. Others streaming goggles -> PC over USB (grep of a local folder of cloned open-source projects + research/non-adb-stream-1210.md)
| who | how | speed |
|---|---|---|
| tinkerglass mods/screencast v0.4.0 | own FunctionFS bulk ffs.tgv, PC libusb | raw NV12 170-190 Mbit/s max on USB 2 (README:14) |
| Bruhkay/...Live-Video-Streamer-Viewer, knpuma/goggle-3-liveview | stock RNDIS, UDP, goggles' own H.264 liveview | <= 20 Mbit/s video; no link MB/s published |
| yi5/AnalG3N, LAP87/OpenDJI | tools/g3_mirror.py: `adb forward` to a socket in dji_glasses (MJPEG); safe_restore: `adb exec-out dd` | none for the USB 2 leg; their 27.47 MB/s is the INTERNAL USB 3 link to the radio die |
| Ammaar-Alam/goggles-bridge, baldden/goggles-cast, dji-moonlight-gui | PC -> goggles (opposite direction) | 20-32 Mbit/s; RNDIS ~30 Mbit/s with loss vs ~100 Mbit/s bulk |
Nobody found streaming over ACM/ttyGS0; our 21 MB/s is new relative to these repos. Angles used: English web + local repos only (no CN/JP search; nothing there suggested it was needed).

## Ranking (MB/s, goggles CPU, risk; adb must survive; owner away)
1. ACM /dev/ttyGS0 (current default): 21 MB/s measured; CPU low, not measured; lowest risk (no mode switch, adb untouched, sender blocks safely). Userspace tuning only: raw termios both ends, write >= 8 KB (dd bs=64k), PC read >= 64 KB. Not expected above ~25 MB/s without a different gadget function (QUEUE_SIZE / request size are compile-time).
2. Stock `rndis,...,acm,adb` + TCP/UDP: 10-25 MB/s probable (29-58 theory), more goggles CPU per byte than ACM, re-enumerates USB, drops adbd children. Gains sockets, not speed. Not now.
3. adb: pull of a file 26-40 MB/s theory; exec-out stream 11.7 MB/s at 64 % core measured (54 ns/B). Keep as control channel.
Unlock for more speed: a SuperSpeed link (gadget claims SS; ACM at 1024 B packets could go well past 40 MB/s) - unproven, needs owner's hands and a USB 3 cable/port.

## Open / next
- Goggles CPU per byte for ACM (dd bs=64k, 10 s) - not done.
- When the owner is back: USB 3 cable into a blue PC port; check `lsusb -t` for 5000M.
- Harmless probe: whether setprop sys.usb.config is allowed from su (do NOT write without a dead-man).

Reused/Adapted/New:
- Reused: research/usb-channel-1210.md, usb-cost-root-1210.md, non-adb-stream-1210.md numbers (ACM 21 MB/s, adbd 54 ns/B, tinkerglass pipe).
- New: BOS SuperSpeed finding, kernel v5.4 u_serial/cdc-acm constants, rc function list, web numbers (adb, RNDIS).
Files made:
- notes/research/fast-stream-link-1210.md - this report - kept
- <scratch>/usb-research/cdc-acm54.c - kernel v5.4 cdc-acm.c copy for reading - kept (scratch, deletable)
