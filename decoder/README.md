# OpenDJI colour-decoder fix

`colour-fix.patch` changes OpenDJI (https://github.com/LAP87/OpenDJI) files `sdr/fm_cvbs_demod.c`, `sdr/fm_cvbs_demod.h`
and `sdr/s2_sdr_daemon.c`. Apply in an OpenDJI checkout prepared as in `../notes/reproduce.md`:

```
cd OpenDJI && patch -p1 < /path/to/free-visor/decoder/colour-fix.patch && cd sdr && ./build.sh
```

The patch holds four fixes (details and proof level: `../notes/decoder-colour-fix.md` and `../notes/decoder-fixes-2-to-4.md`):
1. colour killer compares the burst with measured noise, hysteresis, higher chroma gain cap, colour lock cleared when sync is lost (on air: full colour);
2. interlace: field-2 H-sync relock, vertical-interval lines blanked, frame buffer no longer keeps stale rows (sim);
3. line counter reset at every capture window via `fm_cvbs_discontinuity()` called by the daemon (sim; on air the picture is much better);
4. unconditional H-sync re-phase after a capture gap and line count snapped after V-sync (sim: 33 to 0 junk windows in 360 fields; only a first look on air, not clean yet).
Check of the patch: it applies with `patch -p1` to OpenDJI main + PR #4/#5/#6 + PR #11 guards, and building the daemon with OpenDJI's unchanged
`build.sh` line gives sha256 `07e97d30d61aebf47d3bc3731ebb57b5af9d268f449529bf785bf71a29b88ea6`. No colour fix has been tried with a real analog VTX.
`../tools/swap_daemon.sh` swaps a pushed daemon on the goggles and redoes the bring-up. Note: this patch contains all four decoder fixes. Fix 4 helped clearly in the simulator, but in one short on-air A/B it looked no better than fix 3 (judged by eye from a few stills, so not conclusive); see the main README.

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
