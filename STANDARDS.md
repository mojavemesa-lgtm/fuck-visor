# Goggles standards (newest first)

Say "go back to v1" or "what is on the goggles?". Table for the scripts: `tools/standards.tsv` (newest = last line).

Rule: a new number is given ONLY when a setup becomes the default after passing a soak. Test builds get no number.

Check what is running: `tools/swap_daemon.sh status` (reads the marker file `/data/local/tmp/analog_version` on the goggles and checks the running daemon md5 against the table; prints `unknown/test build` if they do not match).
Add a version: copy its hook to `bin/standards/vN/`, add one line to `tools/standards.tsv`, update this file.


## Public copy: how to get the files the loader checks
Our own add-on and daemon binaries are NOT stored in this repository (build output, git-ignored). Build them, then pin them where `swap_daemon.sh` looks (md5 values below were checked: our builds from these sources give the same md5, including the v2.4 pair fix35scan 2300e5ae... and csscan fbc01c18...):
```
sim/build_hooks.sh cs ov                      # -> bin/s2_ap_hook_g3.m7pick-cs.bin, -ov.bin
sim/hook_m7pick_cs/build_cs_scan.sh           # -> bin/s2_ap_hook_g3.m7pick-csscan.bin (v2.4 hook; checks first that the default cs build still has the pinned md5)
sim/build35.sh; sim/build33b.sh; sim/build35scan.sh   # -> bin/s2_sdr_daemon.fix35, .fix33b, .fix35scan
mkdir -p bin/standards/v1 bin/standards/v2 bin/standards/v2.1 bin/standards/v2.2 bin/standards/v2.3 bin/standards/v2.4
cp bin/s2_ap_hook_g3.m7pick-ov.bin bin/standards/v1/
for v in v2 v2.1 v2.2 v2.3; do cp bin/s2_ap_hook_g3.m7pick-cs.bin bin/standards/$v/; done
cp bin/s2_ap_hook_g3.m7pick-csscan.bin bin/standards/v2.4/
```
Needs clang + lld, arm-none-eabi-gcc, and `ODJI` pointing to your OpenDJI checkout. The "Commit:" ids in this file are from our private working history and do not exist here; the sources are under `sim/`.
The pinned PC-side copies mentioned below (`bin/standards/vN/slowstart*.sh|conf`, `antpicker_g.sh`) are only a record of the md5 of the live files in `tools/`; the loader does not need them. `tools/slowstart.conf` here is the v2.4 one (`PICKER=on`); for v2.3 delete the `PICKER=` lines from it, for v2.2 also delete `EARLY=switch`.

## v8 - full picture + colour fix (2026-12-11) - NEWEST
- Plain words: v2.6 plus the radio-side offload of the second core (CP hook with a 2-deep job queue), the pause-compensated field flywheel, a Lanczos chroma resampler at 15.36 MSPS, and two results seen on the live test bars: **colour fix** (v7: the CP hook no longer averages I/Q pairs, which had lowered the colour subcarrier; CP/AP chroma ratio 0.92 on real captures) and **full-picture fix** (v8: NTSC decode window 262144 -> 278528 B so all 240 rows are inside it; the garbage strip of about 11.7 lines at the bottom is gone). Receive only; all goggles state is RAM and goes away on a power cycle. One unit, colour bars.
- Daemon md5 b1f56218ff040cc72cd0faf438b3282c, CP hook 81daee93ca73f3959c925c116e04a118, AP hook bf5683296f8e28c8b1c237b85817dd5d, receiver script 3f3b7730d41083947186e6515590142d. Rebuild proven 2026-12-11 with `bin/standards/v8/src/rebuild_v8.sh <AnalG3N clone> <outdir>` (upstream 2365b05 / 995f23b + the patches in that folder). Start: `tools/start_analg3n_v8.sh` (`DRYRUN=1` previews).
- Previous: v7 (same without the window fix, `bin/standards/v7`), then v2.6 below. **RANGE WATCH:** the IQ-average removal was only tested at bench signal; if range gets worse, try the CP hook with the average first. Details: `bin/standards/v8/README.md`.

## v2.6 - AnalG3N whole stack (frozen 2026-12-10 from the live goggles; their decoder stays)
- Plain words: the AnalG3N (GPL-3.0-or-later, v9.1, upstream commit 2365b05) daemon + receiver hook + receiver switch + USB3 tool, with our three patches (tmp-path, colour, saturation) and the field flywheel (decode windows placed at the vertical sync so each commit holds one whole field), plus the direct shared-memory picture stream (`odji_canvas_tx -s`). Receive only; all goggles state is RAM and goes away on a power cycle.
- Live numbers (`bin/standards/v2.6/README.md`, `notes/research/analg3n-whole-live-1210.md`): bar end stable in 99.9 % of commits (57-59 % before the flywheel), 58.1 pictures/s (field rate 59.94), daemon CPU 1.20 cores (-17 %), colour on (NTSC burst reference, V sign fix, saturation 0.57 of nominal). One unit, colour bars.
- Daemon md5 8f096db1b76d67120e8723220188a621 (rebuild proven: upstream 2365b05 + `bin/standards/v2.6/src/analg3n-full.patch` + `mk.sh`). Row in `tools/standards.tsv`. Binaries are not stored here (hashes in `bin/standards/v2.6/MD5SUMS`); `tools/restore_v26.sh` (DRYRUN=1 to preview) needs your own build pinned in that folder. `tools/swap_daemon.sh` does not load v2.6 (prints a pointer); no argument still means v2.4.
- Source pieces: `tools/analg3n_bridge/` (patches, `colourfix.py`, `flywheel_apply.py`, measuring scripts), `tools/start_analg3n.sh`. Credit: `CREDITS.md`.

## v2.5 - v2.4 plus always-on goggles to PC stream (2026-12-10)
- Plain words: radio and daemon side as v2.4 (fix33b daemon, overlap hook, slow-start guard, antenna picker). New: an always-on stream of picture + status lines (STA1, about 1 per second) from the goggles to the PC (`tools/goggles_stream.py` + `tools/goggles-stream.service`), JPEG pictures (CTJ1, q90, 4/s, about 85 KB each), `tools/goggles_snap` for a lossless PNG. The stream costs the daemon about 1.6 pictures/s (33.2 vs 34.8; it was 2.3 with the LZ4 pictures).
- Since then (all in `tools/`): the stream link is the USB serial port (ACM, `STREAM_LINK=serial` is the default; `STREAM_LINK=adb` goes back) and the default picture record is raw YUV (CTY1, chroma 1/4 x 1/2, 288,000 B per picture; `GOGGLES_RAW=0` goes back to JPEG 4/s). Measured with the raw route (`notes/research/raw-stream-1210.md`): 51.7 pictures/s to the PC (every decoder commit, decoder 52.8 commits/s), 14.9 MB/s over the serial link, 0 bad records, sender 34 % of a core on the goggles (almost all kernel tty write time; the YUV converter itself is 1.0 ms per picture). JPEG route in the same test: the decoder lost 1.2 commits/s to the sender, raw lost 0. Viewer: `tools/live_view.py` (restart helper `tools/restart_live_view.sh`), sender source `tools/canvas_tx/` (`odji_canvas_tx.c`, `yuv_neon.c`, `build.sh`), record decoder `tools/yuv_rec.py`, link benchmark `tools/stream_bench.py`.
- Undo: `systemctl --user disable --now goggles-stream`; JPEG only: `GOGGLES_RAW=0`; LZ4 pictures: `GOGGLES_JPEG_Q=0` in the service. Notes: `notes/research/usb-channel-1210.md`, `fast-stream-link-1210.md`, `fast-stream-encode-1210.md`. (The "v2.5 logger" idea was superseded by this stream.)

## v2.4 - previous standard (default from the 2026-12-09 evening install; live result in notes/research/v2.4-install-1209.md "Step 4 result")
- Plain words: v2.3 plus (1) the smart antenna picker on the goggles and (2) a per-antenna early-check limit. The picker (`tools/antpicker_g.sh`, started by the guard after the start-up is judged, mode `PICKER=on|watch|off` in `tools/slowstart.conf`) does nothing while the picture lock is healthy; when the lock drops it asks the daemon for ONE scan of all four antennas (new `scan-ant` command) and, if the current antenna is sick, switches to a clean one (ANT2 home, then ANT3, ANT0; ANT1 only if good twice). Rate limits: 8 s between switches, 4 switches/min then freeze. No transmitter (all chains quiet) = stay, back off. Log on the goggles: `/data/local/tmp/picker.log`. The early check now has its own ANT0 limit G0MAX=1.20 (v2.3 judged ANT0 with the ANT2 limit 1.12 and would have refused a healthy ANT0 in 5 of 8 starts). Still a BANDAID for the unknown slow-start cause (notes/BANDAID-slowstart.md).
- Daemon `bin/s2_sdr_daemon.fix35scan` md5 2300e5ae0287e7e65b4a8ad5584d59b5 (fix35 + scan-ant); hook `bin/standards/v2.4/s2_ap_hook_g3.m7pick-csscan.bin` md5 fbc01c185a7b5cac41d2f4576ab7e796 (notes/research/scan-ant-fix-1209.md).
- Pinned copies in `bin/standards/v2.4/`: `slowstart_guard_v24.sh`, `slowstart_early_v24.sh`, `antpicker_g.sh`, `slowstart.conf` (PICKER=on). Check: `md5sum tools/slowstart_guard_v24.sh tools/slowstart_early_v24.sh tools/antpicker_g.sh tools/slowstart.conf bin/standards/v2.4/*`.
- Guard selection: `tools/swap_daemon.sh` uses guard v24 only when `tools/slowstart.conf` has a `PICKER=` line; the v2.3 conf has none, so v2.3 restores to exactly the v2.3 guard + early check.
- Load: `tools/swap_daemon.sh v2.4`. Back to v2.3: `cp bin/standards/v2.3/slowstart.conf tools/slowstart.conf && tools/swap_daemon.sh v2.3` (the picker on the goggles exits by itself when the daemon restarts).
- Unproven / limits: picker tested with a fake daemon (57 checks) and live only on the bench (close test transmitter); behaviour in flight unknown. 1-3 s lock collapses after a scan on ANT3 suspected, not proven.

## v2.3 - previous standard (default 2026-12-09 12:40 to the v2.4 install)
- Plain words: v2.2 plus the EARLY check with antenna SWITCH. Before the daemon starts, the start-up takes one I/Q dump on ANT2 (+0.5 s). If it looks slow (g or 1/g > 1.12, OR circularity >= 0.14) it dumps ANT3 then ANT0 and runs the daemon on the first clean one (mask 0x08 / 0x01) instead of a 26 s redo; if none is clean it does the normal redo. The late guard (v2.2: judge, antsweep, redo) still runs after every start. Log lines carry `ver=v2.3` and `early=OK|SWITCH|...`. Side effect: ANT3 is about 13 dB weaker than ANT2 (-51 vs -38 dB, same TX). Still a BANDAID, cause unknown (notes/BANDAID-slowstart.md). Evidence: notes/research/slowstart-switch-1209.md (50 starts, 12 slow, 11 caught live, 0 false switches; thresholds tuned on the close colour-bar TX only).
- Daemon `bin/s2_sdr_daemon.fix35` md5 a0081f31d13dfa77de2f73efa5a771c2; hook `bin/standards/v2.3/s2_ap_hook_g3.m7pick-cs.bin` md5 d102a89840536cebcaad0af255c4b418 (same as v2.2).
- PC-side files (pinned copies in `bin/standards/v2.3/`, record only, not enforced). The live files in `tools/` must have these md5s:
  - `tools/slowstart_guard_v23.sh` md5 1b945529482128c6628827d7841819b2 (the guard that runs the early check; chosen by swap_daemon.sh when EARLY is log/redo/switch)
  - `tools/slowstart.conf` md5 559c0ee3ab1af89f1ff7efc0fb22ca32 (MODE=redo, ANTSWEEP=on, EARLY=switch)
  - `tools/slowstart_early.sh` md5 437043f72a791b6db9179b445489cc1d (g>1.12 OR circ>=0.14 trigger, commits 1af63be, c8e173c)
  - `tools/swap_daemon.sh` reads EARLY= from slowstart.conf (md5 changes with later edits; not pinned). `tools/slowstart_guard.sh` stays the pinned v2.2 guard md5 3b3a73540b46426b2ce2dcaf9207d3f8 (used when EARLY=off).
- Install / restore v2.3 (this is also the restore target after any test): `cp bin/standards/v2.3/slowstart.conf tools/slowstart.conf && tools/swap_daemon.sh v2.3` (plain `tools/swap_daemon.sh` does the same). Check: `tools/swap_daemon.sh status` prints `marker: v2.3`; the new log line on the goggles (`/data/local/tmp/slowstart.log`) shows `ver=v2.3 ... early=`.
- UNDO to v2.2 (one line): `cp bin/standards/v2.2/slowstart.conf tools/slowstart.conf && tools/swap_daemon.sh v2.2` (conf without EARLY= means the pinned v2.2 guard). One-off without editing: `SLOWSTART_EARLY=off tools/swap_daemon.sh v2.2`.
- Make it survive: nothing runs at goggles boot by itself; every start-up goes through `tools/swap_daemon.sh`, which reads the conf, so the default holds across PC and goggles reboots as long as the conf stays as pinned.

## v2.2 - previous standard, FALLBACK (default 2026-12-09 until 12:40; restore with the UNDO line in v2.3)
- Plain words: exactly v2.1 (fix35 daemon, "cs" hook, antenna 2 fixed, slow-start guard with temperature logging) plus the antenna sweep: on a SLOW start, before the redo, the guard holds ANT0..ANT3 for one lock window each, logs `antsweep a0=..% a1=..% a2=..% a3=..% sig=.. restore=ok`, puts the default mask 0x04 back and reads it back. If one antenna is clean it is also held for 30 s (`hold30_aN=`). Only the PC-side guard changed.
- Daemon: `bin/s2_sdr_daemon.fix35` md5 a0081f31d13dfa77de2f73efa5a771c2; hook `bin/standards/v2.2/s2_ap_hook_g3.m7pick-cs.bin` md5 d102a89840536cebcaad0af255c4b418 (both same as v2/v2.1)
- Guard (pinned, copies in `bin/standards/v2.2/`): `tools/slowstart_guard.sh` md5 3b3a73540b46426b2ce2dcaf9207d3f8, `tools/slowstart.conf` md5 a82c144dd4e812ccd5369713f6401f76 (MODE=redo, ANTSWEEP=on). Record only, not enforced.
- Off switch for the sweep alone: `SLOWSTART_ANTSWEEP=off` or ANTSWEEP=off in slowstart.conf. Fallback: `tools/swap_daemon.sh v2.1` still uses the same live guard file, so for the exact v2.1 guard copy `bin/standards/v2.1/slowstart_guard.sh` back (md5 f72e7f35568ee959ce4936eada8dfbe8) or run with the sweep off.
- Load: `cp bin/standards/v2.2/slowstart.conf tools/slowstart.conf && tools/swap_daemon.sh v2.2` (the conf copy removes EARLY= so the v2.2 guard is used)

## v2.1 - old standard (default 2026-12-09 until v2.2; guard + temperature)
- Plain words: exactly v2 (same fix35 daemon, same "cs" hook, antenna 2 fixed) plus the slow-start guard with temperature logging (BANDAID, notes/BANDAID-slowstart.md). The goggles side is unchanged; the guard runs on the PC inside `tools/swap_daemon.sh`.
- Daemon: `bin/s2_sdr_daemon.fix35` md5 a0081f31d13dfa77de2f73efa5a771c2 (same as v2)
- Hook: `bin/standards/v2.1/s2_ap_hook_g3.m7pick-cs.bin` md5 d102a89840536cebcaad0af255c4b418 (same file as v2)
- Guard (pinned, copies in `bin/standards/v2.1/`): `tools/slowstart_guard.sh` md5 f72e7f35568ee959ce4936eada8dfbe8, `tools/slowstart.conf` md5 9afbbe4daafe0c09528b92eedce3f0a1 (MODE=redo). Check: `md5sum tools/slowstart_guard.sh tools/slowstart.conf`. Not enforced by the loader (record only).
- Log lines carry `soc_t0_c` and `soc_t4_c` (SoC on-chip monitor points, degrees C); `tools/slowstart_pull.sh --temp` shows slow rate per temperature bin.
- Marker: a start-up through v2.1 writes `v2.1`; the goggles that were started before this (marker `v2`) keep reporting `v2` until the next start-up. `status` accepts both because the daemon md5 is shared.
- Load: `tools/swap_daemon.sh v2.1`. v2 stays loadable: `tools/swap_daemon.sh v2`. Note: `v2` loaded by name also goes through the guard (it is a PC-side wrapper); `SLOWSTART=off` for a guard-free v2.

## v2 - old standard (default 2026-12-09 07:56 to v2.1)
- Plain words: the continuous-ring capture ("cs" hook) with the fix35 daemon, antenna 2 fixed. About 34.6 fields/s (15-min soak clean, avg 34.2).
- Daemon: `bin/s2_sdr_daemon.fix35` md5 a0081f31d13dfa77de2f73efa5a771c2
- Hook: `bin/standards/v2/s2_ap_hook_g3.m7pick-cs.bin` md5 d102a89840536cebcaad0af255c4b418 (cs build from commit c4b8bd0)
- Antenna mask AMASK 0x04
- Commit: c4b8bd0 (hook); default set in b548986
- Load: `tools/swap_daemon.sh v2`

## v1 - old standard (live 2026-12-09 05:16 to 07:56; after the 12-08 stall fix)
- Plain words: the overlap ("ov") hook with the fix33b daemon, antenna 2 fixed. About 25 fields/s.
- Daemon: `bin/s2_sdr_daemon.fix33b` md5 1abbc94f3f97672e8b3ccfcc93e6a165
- Hook: `bin/standards/v1/s2_ap_hook_g3.m7pick-ov.bin` md5 b678df6dc4e50d68f6313112e54eef44 (m7pick-ov, commit 00e2025 and later fixes; daemon eb6a475)
- Antenna mask AMASK 0x04
- Commit: e8aaba5 (made the default)
- Load: `tools/swap_daemon.sh v1` (alias `--old`)

Each swap checks both md5s before loading, and uses the pinned hook copy in `bin/standards/vN/`, so rebuilding a hook in `bin/` cannot change what a version means.
