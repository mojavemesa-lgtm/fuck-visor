Copied from the working log on 2026-12-09.

# AnalG3N whole-field TBC line-period fit + 6 ms pause line math on our recorded captures (simulator, 2026-12-09)

VERDICT: EQUAL (no clear gain, no loss). Not worth a live test as a picture fix. Keep the code as a branch.
Reason in one line: on our captures the H-sync edges are already stable to about 0.3 sample inside any clean run, and the real defect is phase jumps (capture stutter) every 3-4 lines in the first part of many windows, which a straight-line comb cannot fix.

Context: offline only; replays recorded IQ dumps of the owner's own ESP32 colour-bar test transmitter through a branch copy of our decoder. Nothing touches the goggles.

## What was built (live decoder untouched)
- sim/branch_tbc/tbc_fit.h : AnalG3N (MIT, d624f1d) tbc_rem_sym / circular-phase scan over 5 ppm candidates / segment split at phase jumps (A:1464-1580), 2-pass OLS t(m)=t0+m*L on inliers (A:3372-3412), 6 ms pause line math (A:3565-3600). SPDX + credit in the header; CREDITS.md row extended. Their V-sync duty integrator and renderer are NOT ported (we keep ours).
- sim/branch_tbc/fm_cvbs_demod_fix32_tbc.c : copy of sim/fm_cvbs_demod_fix32.c (despiker on, as shipped). Switch `tbc_apply` (default 0 = identical to fix32). At the H-sync accept point (where `lead`/`trim` are set) the detected edge (window-sample position + sub-sample fraction) is snapped to the nearest fitted line start if within `tbc_snap_max` (14 samples, A's value); the line buffer start moves by the integer part and `cur_edge_frac` takes the fraction. Edge recording hooks (`tbc_rec`) are for the scorer.
- sim/branch_tbc/replay_tbc.c : harness, window handling copied from sim/branch_analg3n/replay_ag.c (slot by rms, DC, rms>=80 gate, strided, fresh decoder per dump, window fed twice, 2nd scored). Per dump: base decoder, then a clone records edges (pass 1), tbc_fit, then the real decoder re-runs with snapping (pass 2). build.sh builds it; summarize.py makes the table; results/res_tbc16.tsv = all 61 decoded dumps; results/summary.txt.
- Data: the 88 goggles IQ dumps in (private working folder) + iq_run11 (61 decoded, 27 gated; same as the despiker sim).

## Metrics
hs = accepted H-sync edges (locked lines); fr = frames completed in the scored window; jit = rms distance (samples, 15.36 MSPS) of detected edges to their own fitted comb, on segments that could be fitted (raw decoder, before); out = edges in unfittable segments or >18 samples off; skw = rms horizontal shift (px of 640) of each row against the column-median template of the picture; r2r = sd of row-to-row shift difference (px). Only dumps with a usable picture (>=100 rows with contrast and a correlated template, >=40 edges) are in the table: 17 dumps.
"jit after" is 0.00 by construction (snapped edges lie on the comb), so it is not a result. The picture skew / r2r columns are the independent check.

## Table (17 captures, B = unchanged fix32, T = with TBC snap)
```
name        hs B>T   fr B>T  jit(B) out  skw B>T px   r2r B>T px   rows B>T  snapped/not  decode ms B>T (+fit)
m15_0.bin    207>207 1>1   0.54  78   0.94> 0.94  0.73> 0.74 138>138  132/ 75  5.2>6.3+0.008
m25_0.bin    204>204 1>1   0.88  89   1.51> 1.51  1.13> 1.11 145>145  115/ 89  5.4>6.5+0.010
m25_2.bin    183>183 1>1   (nofit) 183 1.35> 1.35  1.42> 1.42 139>139    0/183  5.6>5.5+0.008
m25_3.bin    199>199 1>1   1.21  82   1.38> 1.27  0.71> 1.04 140>140  121/ 78  5.4>5.3+0.012
m25b_3.bin   189>189 1>1   (nofit) 189 1.33> 1.33  1.07> 1.07 140>140    0/189  5.5>7.2+0.012
m45_0.bin     66> 66 1>1   1.22  47   2.18> 2.18  0.32> 0.32 153>153   19/ 47  5.0>5.1+0.004
m45_2.bin    191>191 1>1   0.82  54   1.01> 0.98  0.96> 0.91 138>138  143/ 48  5.4>5.4+0.009
m45_3.bin     67> 67 1>1   (nofit)  67 1.61> 1.61  1.37> 1.37 173>173    0/ 67  5.5>5.0+0.005
off_0.bin    161>161 1>1   2.26  20   0.92> 0.94  1.33> 1.33 115>115  140/ 21  5.6>5.4+0.009
off_1.bin    158>158 1>1   0.85  52   4.05> 4.08  0.64> 0.65 154>154  106/ 52  5.1>5.2+0.011
off2_0.bin   190>195 1>1   0.95  66   1.04> 1.34  0.91> 1.06 117>139  124/ 71  5.3>5.7+0.013
off2_1.bin    78> 78 1>1   1.37  10   0.97> 0.97  0.76> 0.76 105>105   68/ 10  6.9>5.4+0.006
off2_2.bin   210>210 1>1   1.76  72   0.91> 0.99  0.57> 0.56 147>147  138/ 72  5.4>7.4+0.011
off_2.bin    197>197 1>1   2.21  39   1.59> 1.44  1.41> 0.98 166>166  167/ 30  5.6>5.6+0.009
off_3.bin    204>204 0>0   1.18  61   0.78> 0.88  0.37> 0.33 154>154  143/ 61  5.4>5.4+0.008
probe2.bin   205>205 1>1   1.57  49   0.96> 0.98  0.67> 0.70 126>126  158/ 47  5.4>5.3+0.011
probe3.bin   190>190 1>1   0.87  10   0.50> 0.11  0.71> 0.14 176>176  180/ 10  5.6>5.6+0.009
```
(decode ms differences of +-1 ms are timer noise on a shared PC; the timing columns of the same decoder vary that much run to run.)

Totals over the 17: locked lines 2899 > 2904 (+5, all from off2_0); rows 2426 > 2448; frames 16 > 16. Skew: 3 better, 3 worse, 11 equal (+-0.05 px); mean 1.355 > 1.347 px, median 1.04 > 1.27. Row-to-row: 3 better, 2 worse, 12 equal; mean 0.89 > 0.85. Cost: fit 0.008 ms per window (x86) on top of an edge pass; in this sim pass 1 is a full decode, a live build needs a cheap edge-only pre-pass (not measured).
Better: probe3 (skew 0.50 > 0.11), off_2 (r2r 1.41 > 0.98). Worse: off2_0 (1.04 > 1.34 while rows 117 > 139, more rows are now drawn so not comparable), m25_3 (r2r 0.71 > 1.04), off2_2 (small).

## Why there is nothing to gain here
- Edge spacing of the ESP bars source is 976.2 +- 0.15 samples (NTSC). A debug listing of m25_3 shows the phase of the edges (position mod line): stable to 1 sample for edges 53 onward, but the first 53 edges (about 5 ms of the 16 ms window) jump phase every 3-4 lines (stutter in the capture). Segments of 3-4 lines are shorter than the fit minimum (18 edges), so they stay unsnapped (`unsnapped` column; 3 of the 17 dumps have no fittable segment at all). The fit works only in the clean tail, where there is little to fix.
- Snapping to a straight comb can also remove real timing wobble of the transmitter; sub-pixel skew went up in a few captures.
- AnalG3N's segment table has 4 slots (their one 6 ms pause per field). Our windows need more; the port uses 16 (GUARD comment in tbc_fit.h). With 4 slots the fit failed on most dumps (first run of the sim, same table otherwise).
- Pause line math (A:3565-3600): unit test on the longest clean run of each dump with a 92160-sample (6.000 ms) hole cut out of the time axis: 11 of 11 testable dumps predict the exact whole-line count (3 further dumps lacked a second clean half, 47 had no run of 40 edges). This only proves the formula is self-consistent. Our decoder already places lines after a gap with its own V-sync staging, and our real gate gaps are 169/507 ms, not 6 ms, so this part has nothing to improve yet.

## What a live build would need (only if the owner wants to try anyway)
- sim/s2_sdr_daemon_fix32.c includes fm_cvbs_demod_fix32.c: add the tbc_fit.h functions (replace libm cos/sin/atan2/hypot by A's fs_cos_d / fs_sin_d / fast_atan2f from A:27-60, the daemon is freestanding) and the hook at the H-sync accept block (`fm_cvbs_demod_fix32_tbc.c` lines ~632-645 and the `cur_edge_frac` line ~659) into sim/fm_cvbs_demod_fix32.c.
- A cheap edge-only pre-pass over the window (sync_lpf + threshold crossing, no rendering) to feed tbc_fit; it adds latency of one capture window.
- Switch name: global `volatile int tbc_apply` (default 0), set by a new daemon command next to the existing despiker switch (`ag_despike_on`, set-despike); needs a new command id.
- Not recommended until a capture without stutter (real camera VTX, longer than 20 ms) shows line-start jitter above ~1 sample.

## Caveats
Single-window 2-pass replay; ESP bars + beat pattern source; skew metric is crude on diagonal colour beat stripes (constant slope removed by the r2r measure only); no goggles run; decode times are x86 estimates.

Reused/Adapted/New: Reused replay_ag.c window logic, fix32 decoder, iq_run9/11 dumps. Adapted AnalG3N A:1464-1580, 3372-3412, 3565-3600 (MIT, d624f1d). New replay_tbc.c scorer (skew, jitter, clone/pass-2), summarize.py, edge_phase_dbg.py.
Files made (sim/branch_tbc/): tbc_fit.h - fit + pause math port - kept; fm_cvbs_demod_fix32_tbc.c - decoder copy with switch - kept; replay_tbc.c - harness - kept; build.sh - kept; summarize.py - table - kept; edge_phase_dbg.py - edge phase listing (TBC_DBG=1 on replay_tbc) - kept; results/res_tbc.tsv - first run with 4 slots (fit failed on most) - kept as record; results/res_tbc16.tsv, results/summary.txt - final - kept.
Revert: git rm -r sim/branch_tbc research/analg3n-tbc-sim-1209.md (private working log); git checkout CREDITS.md (no live file changed).
