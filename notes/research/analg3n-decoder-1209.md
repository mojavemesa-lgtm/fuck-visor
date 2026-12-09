Copied from the working log on 2026-12-09.

# AnalG3N sdr/fm_cvbs_demod.c vs upstream OpenDJI vs ours (2026-12-09)

Read depth: SKIMMED. I read the header comments, all block comments (grep), and ~25 code windows
(lines 125-160, 213-240, 283-360, 418-435, 486-500, 572-590, 640-660, 1431-1475, 1756-1762, 1873-1990,
2758-2775, 2845-2860, 2905-3048, 3197-3330, 3543-3650, 3729-3760, 3971-3995). Not read line by line:
the bodies of tbc_render_slice (1659-2330), tbc_analyze_slice (2351-2445), segment render (2446-2757),
pp pass 2 (2886-3190), blit (4028-4180). Claims from their comments are "claimed", not verified.
Files: A = (other repo checkout) (4189 lines), U = (other repo checkout) (466),
ours = (private working folder) (831; daemon fix31 includes fix9.h, s2_sdr_daemon_fix31.c:38).

Big picture: A keeps the old per-sample streaming decoder (lines 241-1260, enhanced) AND adds a second,
whole-field "TBC" decoder (1431-3730) plus a half-field "beam-racing" slice variant (3729-4000) that
runs on the goggles ARM with NEON on 3 cores, fed by a daemon that cuts the radio stream at the 6.000 ms
Sparrow2 DMA pauses. Ours = upstream streaming design + many vertical-lock/capture-gap fixes; no TBC, no post-filter.

## Technique table
| # | Technique (A file:line) | Status |
|---|---|---|
| 1 | 450 kHz sync-separator LPF (A:150) | upstream-already (U:82); ours fix9:80,505 |
| 2 | Outlier-gated 3-tap median FM click despiker on baseband (A:213-240, used A:1260ff,1449) | NEW-to-us (ours has no despike; grep found none) |
| 3 | Per-line sync-tip/back-porch clamp w/ smoothed sync height, 40-IRE span, sync threshold locked at 50% sync-blank midpoint, black-level damping (A:283-348) | partly in ours (adaptive envelope on sync_lpf fix9:511; flywheel 670); the smoothed-blank damping and midpoint-locked threshold are NEW |
| 4 | Burst PLL running on every line incl. VBI, PAL/NTSC detect from burst votes and from H-period discriminator (A:349-470) | ours has burst lock + ACC + colour killer + PAL +-45 deg vote (fix9:212-353); H-period std discriminator NEW (ours uses a 325-line PAL autodetect, fix9:684) |
| 5 | Burst coherence test |E[c]|/E[|c|] > 0.55 (A:577) | ours has a different test: power vs off-frequency noise at fsc+-1.25 MHz (fix9:116-119,250-277) = also-in-ours (better-suited) |
| 6 | Half-subcarrier-cycle 1D comb (A:645) | upstream-already (U:194-217); ours fix9:405-436 |
| 7 | 5-tap chroma LPF + PAL 1-line delay average | upstream/ours-already (fix9:437-470) |
| 8 | Global field histogram sync slicing p2/p98 + 16-tap boxcar sync separator, one pass per field (A:1431-1440, 3206-3260) | NEW (ours slices per sample with leaky integrator) |
| 9 | Circular-phase PAL/NTSC consensus + 2-pass OLS regression t(m)=t0+m*L: fits exact line period (crystal ppm drift) and sub-sample position of EVERY H edge over the whole field, segmented to survive jumps (A:1473-1617, 3300-3430) | NEW. This is real time-base correction; ours is a causal flywheel |
| 10 | Broad-pulse duty integrator V-sync (centroid, wrap-around) with dark-VBI fallback -> modulo-312/262 line map (A:1436, 3543-3560) | NEW as method; ours = train-of-broad-pulses test fix5 (fix9:607-656) = same goal |
| 11 | DMA-pause aware: segments never straddle a 6 ms pause; vertical origin carried across pauses by checking (gap+k*6ms)/L is an integer line count within +-0.06 (A:1489-1517, 3415-3433, 3565-3600) | NEW. Ours handles a capture gap by "staged lines placed backwards from next V-sync" (fix9:104-110,637) but has no pause-length arithmetic. |
| 12 | Render multiple V-sync segments per field, fill 1-3 row gaps by causal 2D median, >=4-row gap copied from previous field (A:3615-3715) | NEW (ours: rows older than CVBS_ROW_MAX_AGE go black, fix9:695) |
| 13 | 280-line coherent burst average across the field (+24 dB burst SNR, no B&W flicker) (A:1431 item 6, 2577) | NEW (ours decides colour per line with killer + hold) |
| 14 | True 2D adaptive comb (adjacent-line, gated) in QUALITY mode (A:1900-2070) | NEW (ours is 1D only) |
| 15 | 9-tap 5.5 MHz Hamming-sinc FIR luma LPF, NEON (A:1702-1760) | NEW (ours: 1-pole only, constructor LPF) |
| 16 | "Rainbow-confetti" detector (2D chroma jump score per row) + chroma-only replacement from clean rows, tightened luma median on chaos rows (A:2822-2940) | NEW |
| 17 | Edge-gated 5-tap Y/UV denoise, 2D impulse median, edge unsharp (A:2947-3025) | NEW |
| 18 | Static-only temporal NR (Y 75/25 only where |d|<9; UV 50/50 only where Y and UV both static) (A:3026-3047, state A:123) | NEW |
| 19 | Half-field beam-racing slice decoder: decode top half (rows 0..half_h+2) then bottom half, ~8-10 ms latency; verifies V-sync each slice, rejects >4-line jump, needs >=65% H-lock else full-field fallback (A:3729-3990) | NEW. Frame-rate/latency trick, needs the TBC state from 9/10 |
| 20 | Per-slice RF gain/brightness histogram tracking, blended into locked thresholds (A:3750-3790) | NEW |
| 21 | 4:3 pillarbox 480x360 in 640x360 output, 2:3 / 4:5 vertical scaling, NEON blit (A:4028-4180) | ours has 2:3 / 4:5 scaling (fix9:785-803); pillarbox NEW-minor |
| 22 | Zero-libm NEON math, 3-core parallel render (parfor) | engineering, not signal gain |
| 23 | 6.5 MHz audio notch / 2.92 MHz beat handling | NOT PRESENT in A (grep for notch/2.92/6.5/audio/moire: only a comment that the Sparrow2 hardware already does a 4-tap [1,1,1,1]/4 antialias before 2:1 decimation, A:1756). A does not answer the moire problem. |

## Ranking of NEW-to-us for our open problems (TODO.md (private working log): stalls, 2.92 MHz moire, frame rate, quality, colour)
Caveat: our freezes/stalls are in the radio/DMA/daemon path (TODO items 1-5 are all daemon/logger), not in demod math, so no decoder item fixes them directly.
1. #11 + #19 pause-aware vertical origin: if our stalls/bad starts come from 6 ms DMA gaps desyncing line count, this is the cleanest fix. Port only the integer-line-count check, small.
2. #9 OLS line-period fit (+#8 histogram slice): replaces causal flywheel, gives stable geometry; cure for wobble/tearing; moderate port (needs a whole-field buffer).
3. #18 + #17 + #16 post-filter (NEON): cheapest big picture-quality gain, independent of lock logic; pure pixel-domain, can be run on our output rows. Note #16 only treats chroma confetti, not a luma moire.
4. #14 2D comb: removes dot crawl / cross-colour on real cameras; needs a line buffer; ours cvbs from ESP test source gains little until a real VTX.
5. #2 click despiker: tiny, helps noisy FPV links; try first (10 lines).
6. #12 gap fill from previous field: hides partial-frame dropouts (stall look); small.
7. #13 field-wide burst average: helps colour dropout (our "B62 vs 159" burst loss item).
8. #15 sinc LPF: only mild. #19 alone: half-frame latency, needs 9/10 first.
2.92 MHz beat: nothing here helps; stays our own work (notch in the baseband or at the radio).

## Open-source note
A is MIT, fork of OpenDJI: borrow with SPDX/credit lines kept. Best pieces to copy: despike_bb_sample (A:213-240), tbc_eval_circ_R / OLS (A:1473-1617,3300-3430), pause propagation (A:3565-3600), tbc_pp_yuv_slice (A:2886-3190). Commit hash of A not checked (fork point 222125d, big commit c739df3 per brief).

Reused/Adapted/New: none built; read-only comparison.
Files made: (private working folder) - this report - kept. (Scratch (private working folder) on pc - comment grep - throwaway.)
