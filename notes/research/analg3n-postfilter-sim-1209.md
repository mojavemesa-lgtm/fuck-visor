Copied from the working log on 2026-12-09.

# AnalG3N post-filter + click despiker on our recorded captures (simulator, 2026-12-09)

VERDICT: despiker = worth porting (small, halves the click count, near-zero cost; but it does NOT lower line noise in the picture).
Post-filter = NOT as shipped (it turns our colour pictures grey); a retuned chroma-smoothing part is UNCLEAR (halves chroma line noise, luma slightly worse, needs the owner's eyes / a real VTX capture).

## What was built (branch copy, live decoder untouched)
- sim/branch_analg3n/fm_cvbs_demod_fix9_ag.c : copy of sim/fm_cvbs_demod_fix9.c (the decoder the fix31 daemon includes) + AnalG3N despike_bb_sample (A:205-240) called at the top of process_baseband_sample. Off by a global flag.
- sim/branch_analg3n/analg3n_pp.c : AnalG3N post-filter, A:2765-3147 copied verbatim (their scalar #else branch, NEON forced off, TNR off because windows are not consecutive frames) + a small 640x360 ARGB driver. One knob added: ag_chaos_thr (their value 52).
- sim/branch_analg3n/replay_ag.c : harness. Window handling copied from sim/replay.c (slot by rms, DC, rms>=80 gate, strided process); fresh decoder per dump, window fed twice, 2nd scored. build.sh builds it.
- Licence: source commit d624f1d of (other repo checkout) Its LICENSE is MIT (c) 2026 LAP87, NOT GPL-3 as the brief said; MIT/credit lines kept in the code headers. (Twotoz code in cmb.py is the GPL one, not involved.)
- Data: all 88 real goggles IQ dumps in (private working folder) + iq_run11 (61 pass the rms gate and are decoded; 27 gated), plus 29 strong 2 ms windows in scratch/ant01/ac/*.c.bin. Raw rows: sim/branch_analg3n/results/*.tsv; images results/cmp_m25_2.png (cmp_m25_2.png: base | PP as shipped | PP+despike; cmp2.png: base | PP no-confetti | PP no-confetti+despike) and cmp2.png.

## Scores (same definitions as our harness)
spikes = cmb.spikes() run count (|d[n]-(d[n-2]+d[n+2])/2| > 2 rad, runs) on the demod stream before/after the despiker. lln_y/u/v = rms of row y minus mean of rows y-1,y+1 on the 640x360 blit (rows 8..351, cols 8..631); badrows = luma rows with lln > 12. Lower = better. Pictures that are blank in any compared config are dropped from the means.

### Despiker (ds), all 61 decoded dumps
- spikes 305,668 -> 158,291 (-48 %). Strong clean 2 ms windows (ac): 123 -> 61 spikes, 102 samples replaced (so it is not a no-op even there).
- Picture line noise unchanged or slightly worse: run11 (colour, real RF, n=15) lln_y 15.02 -> 14.80, lln_u 20.15 -> 21.63, lln_v 13.53 -> 14.47; run9 (n=15) lln_y 21.02 -> 22.24, badrows 111 -> 126. Cause: picture noise there is geometry/tear and beat stripes, not 1-sample clicks. Decode state also flips (some blank frames become non-blank and vice versa), so single-frame picture deltas are noisy.

### Post-filter (pp), run11 colour captures, n=15
| config | lln_y | lln_u | lln_v | badrows |
| off | 15.02 | 20.15 | 13.53 | 31.3 |
| pp as shipped (pp=1) | 15.48 | 4.18 | 3.07 | 33.9 |
| pp, chaos stage off (pp=2) | 15.76 | 11.10 | 7.95 | 34.3 |
Visual check (results/cmp_m25_2.png): pp as shipped makes the picture GREY. Their confetti detector (A:2880, counts horizontal chroma jumps > 26 over 6 px that also differ from rows +-2) fires on 210+ rows of our diagonal beat-stripe colour pictures (chaosrows 217 on m25_2, 193 on off_0), and then replaces U/V by 128. The low lln_u/v is fake: it is "no colour". With the chaos stage off (cmp2.png, centre) colour stays, chroma line noise is cut about 45 %, luma is +0.7 worse (unsharp + 5-tap on already-noisy luma), badrows +3. On the run9 bars (no colour), pp gives lln_y 21.02 -> 20.42 but badrows 111 -> 137.
- Combined ds+pp(2): spikes as ds, chroma as pp(2), luma 15.72 (no extra gain from combining).

## Cost per field (x86 host, -O2, scalar; the goggles A55 is slower per clock but has NEON)
- Despiker: decode time per 245,760-sample window 4.8 -> 7.6 ms median (includes the probe-buffer stores, so an upper bound): ~11 ns/sample x86. Estimate on the A55 at ~10-15 cycles/sample x ~256 k samples/field = ~3 M cycles = ~2 ms at 1.5 GHz. UNMEASURED on the goggles.
- Post-filter scalar: 3.3 ms median (max 4.05) per 640x360 frame on x86. Their comment claims ~12x from NEON on A55; so ~0.3-1 ms estimated. UNMEASURED.
- Both fit a 16.7 ms field if the daemon has headroom; the M7 radio side is untouched (both run in the A55 daemon, not on the M7). Not checked: actual daemon headroom today.

## Recommendation / next
1. Port despike_bb_sample into the live daemon decoder (11 lines, flag-gated, A/B on goggles via adb): clear click reduction, tiny cost. Do not expect picture-noise change.
2. Do NOT port the post-filter as is. If wanted: port only the U/V 1-row spike median + edge-gated 5-tap (A:3000-3040 region) and drop/retune the chaos stage (thr well above 52) and the luma unsharp; judge on a real VTX/camera picture, because our captures are an ESP bars test source with a beat pattern.
3. TNR (their static temporal NR) was not tested (needs consecutive frames).
Caveats: single-window, 2-window-warmup replay; many dumps are noise slots or half pictures; picture metric is crude for bars; no goggles run.

Reused/Adapted/New: Reused sim/replay.c window logic + cmb.spikes definition + iq_run9/11 and ant01/ac dumps. Adapted AnalG3N A:205-240 and A:2765-3147 (MIT, d624f1d). New replay_ag.c scorer, lln metric.
Files made (all under sim/branch_analg3n/): fm_cvbs_demod_fix9_ag.c - decoder copy with despiker - kept; analg3n_pp.c - post-filter port - kept; replay_ag.c - scorer - kept; build.sh - kept; results/ - TSVs and 2 comparison PNGs - kept (full image set kept privately)
Revert: git rm -r sim/branch_analg3n research/analg3n-postfilter-sim-1209.md (private working log) (no live file changed, no backups needed).
