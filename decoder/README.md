# OpenDJI colour-decoder fix

`colour-fix.patch` changes OpenDJI (https://github.com/LAP87/OpenDJI) files `sdr/fm_cvbs_demod.c`, `sdr/fm_cvbs_demod.h`
and `sdr/s2_sdr_daemon.c`. Apply in an OpenDJI checkout prepared as in `../notes/reproduce.md`:

```
cd OpenDJI && patch -p1 < /path/to/free-visor/decoder/colour-fix.patch && cd sdr && ./build.sh
```

`colour-fix.patch` is the STANDARD build (private sync 3, 2026-12-08): fixes 1-11, details and proof level in `../notes/decoder-colour-fix.md`, `../notes/decoder-fixes-2-to-4.md`, `../notes/decoder-fixes-5-to-10.md`, `../notes/decoder-fixes-11-to-14.md`:
1. colour killer compares the burst with measured noise, hysteresis, higher chroma gain cap (on air: full colour);
2-4. interlace field-2 relock, vertical-interval blanking, line counter reset per capture window, H-sync re-phase after a gap;
5. V-sync from a train of broad pulses (cures a rolling picture caused by false V-syncs);
6. BANDAID: the first 5.4 ms of every window are skipped (unexplained start-up disturbance), `set-skip 0` disables;
8. demod + render in a worker thread;
9. opt-in on-radio FM demod (`set-demod radio`), which needs the hook from `onradio-hook.patch`: 10.37 seq/s vs 6.00 raw on air;
10. radio-mode pre-send / no sleep / window length options (`set-presend`, `set-sleep`, `set-window`);
11. two demod/render worker threads (`set-workers`, default 2): on air the frame rate is the same (about 9.7-10 seq/s) but the share of radio frames that lock rose from 74 % to 87-89 %, and it looked smoother watched live.
(Fix 7, async USB prefetch, did not work and is not in the patch.) After applying, push the built daemon to the goggles and start it with `../tools/swap_daemon.sh` (no arguments = this standard).

`experimental-fix14.patch` (apply AFTER `colour-fix.patch`; only `sdr/s2_sdr_daemon.c`) adds fixes 12-14, all optional commands that do nothing unless used:
- fix 12: `set-gate 0|1`, `set-workers 1|2|3`. Proven live: `set-gate 0` gives more but partial windows (about 16-17 refreshes/s, less video per second, worse lock); it also proves the receiver is gated. 3 workers: no gain. Keep the defaults (gate 1, workers 2).
- fix 13: `gate-scan N` (measures the receiver's listen cycle: proven live, 507 ms cycle, see `../notes/radio-gate.md`), `set-phase` and `mem-survey` (host-tested only, never run on the goggles).
- fix 14: `r32 ADDR [COUNT]` / `w32 ADDR VAL` memory read/write through the hook, data memory only, refused for code/TX addresses. Host-tested parser; the USB part was exercised once live only for the slot-flag test in `../notes/radio-gate.md`.
Older patches, kept for reference: `older/colour-fix-fix9.patch` (fixes 1-9, the previous standard) and `older/experimental-fix10.patch` (layered on that one; fix 10 is now inside `colour-fix.patch`).

Checks (2026-12-08): against the OpenDJI tree used here (main + PR #4/#5/#6 + PR #11 guards, files `sdr/fm_cvbs_demod.{c,h}`, `sdr/s2_sdr_daemon.c`), `colour-fix.patch` applies with `patch -p1` (dry run clean, result identical to `sim/s2_sdr_daemon_fix11.c` + `sim/fm_cvbs_demod_fix9.*` with the includes renamed), then `experimental-fix14.patch` applies on top (result identical to `sim/s2_sdr_daemon_fix14.c`). The patched demod compiles on the host with gcc. Building the daemon with OpenDJI's unchanged `build.sh` clang line gives sha256 `63ae5e55431e2117d807c3847130480ecec3c493c2e89cf8168811e1fe8ec1f5` (fix 11, unstripped) and `edc797b0d90ab1f3a57b6d22cea9caf10e45a8a84598ed87f19630ffa9d22408` (fix 14); `../sim/build11.sh` / `../sim/build14.sh` build from `sim/` and give `2fb05a25...` / `d6d2c0d4...` (full sha256 in `../notes/fix11.md`, `../notes/fix14.md`) because the symbol table holds other file names (stripped, both routes are byte-identical). The hook from `onradio-hook.patch` is unchanged (byte-identical to the blob used on air, sha256 `1474af3c78992ad6cc75171d50a88d7d4026d6ac7c5df51335b05ae1e7737cb9`). No fix has been tried with a real analog VTX.
`../tools/swap_daemon.sh` swaps a pushed daemon on the goggles and redoes the bring-up (needs `OPENDJI` set to your OpenDJI checkout).

The patched files remain under OpenDJI's MIT licence:

```
MIT License

Copyright (c) 2026 LAP87

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
```
