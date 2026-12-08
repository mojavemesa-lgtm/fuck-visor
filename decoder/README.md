# OpenDJI colour-decoder fix

`colour-fix.patch` changes OpenDJI (https://github.com/LAP87/OpenDJI) files `sdr/fm_cvbs_demod.c`, `sdr/fm_cvbs_demod.h`
and `sdr/s2_sdr_daemon.c`. Apply in an OpenDJI checkout prepared as in `../notes/reproduce.md`:

```
cd OpenDJI && patch -p1 < /path/to/free-visor/decoder/colour-fix.patch && cd sdr && ./build.sh
```

`colour-fix.patch` holds fixes 1-9 (details and proof level: `../notes/decoder-colour-fix.md`, `../notes/decoder-fixes-2-to-4.md`, `../notes/decoder-fixes-5-to-10.md`):
1. colour killer compares the burst with measured noise, hysteresis, higher chroma gain cap (on air: full colour);
2-4. interlace field-2 relock, vertical-interval blanking, line counter reset per capture window, H-sync re-phase after a gap;
5. V-sync from a train of broad pulses (cures a rolling picture caused by false V-syncs);
6. BANDAID: the first 5.4 ms of every window are skipped (unexplained start-up disturbance), `set-skip 0` disables;
8. demod + render in a worker thread;
9. opt-in on-radio FM demod (`set-demod radio`), which needs the hook from `onradio-hook.patch`: 10.37 seq/s vs 6.00 raw on air.
(Fix 7, async USB prefetch, did not work and is not in the patch.)
`experimental-fix10.patch` (apply AFTER colour-fix.patch) adds radio-mode pre-send / no sleep / shorter window: partly tested, EXPERIMENTAL.

Checks (2026-12-07): `colour-fix.patch` applies with `patch -p1` to OpenDJI main + PR #4/#5/#6 + PR #11 guards (files sdr/fm_cvbs_demod.{c,h}, sdr/s2_sdr_daemon.c), then `experimental-fix10.patch` and `onradio-hook.patch` apply too. The patched demod compiles on the host with gcc. Building the daemon with OpenDJI's unchanged `build.sh` clang line gives sha256
`c26517ce6cc0b3b589e0fdec0b8090d10b860ada0719ad95ba225758370aad6d` (fix 9, unstripped) and `c62e1360019cafeb76743da003d706fe9954e67fe5624872dc0e3b76830d375d` (fix 10); `../sim/build10.sh` builds both from `sim/` and gives `a0be6f67...` / `5988a34d...` because the symbol table holds other file names (stripped, both routes are byte-identical). The hook built from `onradio-hook.patch` with the `build.sh` ARM line is byte-identical to the blob used on air (sha256 `1474af3c78992ad6cc75171d50a88d7d4026d6ac7c5df51335b05ae1e7737cb9`). No fix has been tried with a real analog VTX.
`../tools/swap_daemon.sh` swaps a pushed daemon on the goggles and redoes the bring-up (no arguments = standard: fix 9 + on-radio hook).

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
