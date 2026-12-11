# v8 - full picture and correct colour on the goggles' own radio (2026-12-11)
Receive only: all goggles state is RAM and goes away on a power cycle. Built on the AnalG3N decoder (GPL-3.0-or-later, upstream https://codeberg.org/yi5/AnalG3N); our changes are the patches in `src/`.
Binaries are not stored here: `MD5SUMS` holds the hashes, `src/rebuild_v8.sh` rebuilds all four files from an AnalG3N clone and prints the same hashes (rebuild proven 2026-12-11).

## What v8 adds
- **v7 colour fix (CP hook)**: the radio's second core (CP, 624 MHz) no longer averages every two I/Q samples before the FM demodulation step. On real captures that average lowered the colour subcarrier (CP/AP chroma amplitude ratio 0.92); without it the colours match. The 2-deep job queue and the AP side are unchanged. Daemon side of v7: Lanczos fractional-delay chroma resampler also at 15.36 MSPS (8-tap NTSC / 12-tap PAL).
- **v8 full-picture fix (daemon)**: at 15.36 MSPS NTSC the decode window was 262144 B = 268.5 lines, but the 240 picture rows start about 40 lines into the window, so the last rows were garbage (a strip of about 11.7 lines at the bottom). The window is now 278528 B (34 x 8192 = 285.3 lines). 10.24 MSPS, 7.68 MSPS and PAL are unchanged.
- Checked by eye on the live test bars: colour right, bars reach the bottom edge. Predicted from the analysis (not yet measured with the stats script): 60 pictures/s, decode time per field about +6 %.

## Files (hashes in MD5SUMS)
- `s2_sdr_daemon` = upstream 2365b05 + `../v2.6/src/analg3n-full.patch` + `src/daemon-v2.6-to-v8.patch` (= `daemon-v2.6-to-v7.patch` then `daemon-v7-to-v8.patch`, the last one is the 2-line window change), built with `../v2.6/src/mk.sh`.
- `s2_cp_hook_g3.bin`, `s2_ap_hook_g3.bin` = upstream 995f23b (v9.2.0 + NTSC V-sign default) + `src/hooks-v9.2-to-v8.patch` (AP: 2 CP jobs in flight, ordered publish; CP: 2-deep job queue, no IQ average). Build lines are in `src/rebuild_v8.sh` (arm-none-eabi-gcc, Cortex-M7, -Os).
- `s2_rf_switch.test1.sh` = upstream `installer/payload/s2_rf_switch.sh` + `src/rf_switch-v7-v8.patch` (paths under the goggles' tmp folder, CP hook staging block).
- Start: `tools/start_analg3n_v8.sh` (checks MD5SUMS, then pushes the four files; `DRYRUN=1` prints them and stops). Put your own builds into this folder first. `FALLBACK=v7` uses `bin/standards/v7`.

## RANGE WATCH
Removing the IQ average (v7, kept in v8) was only tested at bench signal strength. If range or weak-signal pictures get worse, go back to the CP hook with the average (upstream CP hook plus the 2-deep queue only) before suspecting anything else.

## Licence
AnalG3N parts: GPL-3.0-or-later, copy in `../v2.6/src/AnalG3N-LICENSE-GPL-3.0` (MIT copy next to it for older files). The patches are derived works and carry the same licence.

Measured live on 2026-12-11: 60 fps, ovr=0, decode 11.6-12.8 ms per frame (v7: about 9.5 ms); bars reach the bottom of the picture, box position unchanged.
