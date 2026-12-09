# Good vs bad starts (8-10 vs ~4 pic/s) - offline analysis of today's labelled runs (2026-12-08)

> **Update 2026-12-09:** written 2026-12-08 on fix28. With the mute-lock about 1 in 5 starts is slow (README.md); the cause is still unknown.
Offline only (no adb, no goggles). Scripts (scratch, not repo): (scratch folder, not in the repo) gb2.py, gb3.py, gb4.py
(+ inline checks). Data: research/m7live/{b1,c0-c3,d0-d3}, (private working log) research/pairpick/live/f30_* (private working log) (c0c/d03 = pair masks, excluded),
same segment trim as score_live.py (mark+3 s .. end-1.5 s, radio==1). Good = pic/s > 7. f0/f1/f2 have no wt.csv (dead/failtest runs).
Labels: GOOD b1 c0 c1 c2 c3 d1 a28 b30 e2 e3 h28 (11); BAD d0 d2 d3 e1 e4 f_auto g30 (7).
Builds on notes/bimodal-1208.md (which found the same split on the earlier s/d/r runs); this re-checks it on today's runs.

## Q1 What differs (all MEASURED unless marked ARGUED)
1. The only thing that separates good from bad is the content of the STRONG-level windows. Full windows (162832 B) fall in
   three I/Q levels: low ~1850 (rms_x10), strong ~17000-18300, very-high >=25000.
   - Low-level windows give pictures in BOTH modes: good 74-93 %, bad 54-88 % (e1 54 %, others 77-88 %).
   - Strong windows (gain label mostly 0x2b, ~5.1-5.4 per s): good 70-99 % pictures, median hsync 100;
     bad 3-6 % pictures, median hsync 1 (e1: hsync 70-90, still class 1).
   The 8 -> 4 pic/s drop is exactly the strong windows' ~5 pic/s going missing.
2. Window arrival vs the 507 ms cycle is the same in both modes. Phase was anchored on the 0x0a->0x2b label switch, 50 ms bins (gb4.py).
   - Counts per bin match: the 0-150 ms bins hold ~125-135 windows in both; strong windows sit at -40..+200 ms in both.
   - Fitted period 506.8-508.2 ms in both. Anchor spread 15-27 ms in both.
3. Window length and count are identical. Every full window has bytes 162832 and nA 162816, filled=1. Windows/s 21-26 in both.
4. Gain words: exactly 3 values in every run: (0x0a, 0x0a2b...=170590464), (0x2b, 724238592), (0xec, 3962241280).
5. Status files (all keys): nothing differs except outcome counters.
   - demod_radio_locked/frames at ~42 s: good 0.47-0.55, bad 0.25-0.29 (e1 0.47 with color_locked=0). This is a symptom, not a cause.
   - coasted: good 14-36, bad 173-242 (e1 31).
   - signal_db -32..-89 and burst_amp are random, no separation.
6. Bring-up logs are identical except tick counts (3126-3150 / 6699-6739, no separation) and USB device numbers.
   Every start is a full radio reboot (BootROM brload).
7. Set at start, and it stays. The first ~6 strong windows are class 3 (start-up) in both modes. From then on, bad runs give
   class 1 on nearly every strong window for the whole ~40 s, and good runs give class 2.
8. Small level shift: median strong-window rms_x10 is 17260-17395 in bad starts and 17403-18087 in good starts
   (9 of 11 good starts at 17983-18087; c1 17403 and d1 17411 are good). It touches at the edge (f_auto 17395 vs c1 17403),
   so it is not a clean separator.
   ARGUED reading: the level sits near a cap. A clipped noise-like signal reads a few % lower than a constant-envelope FM carrier.
9. The radio's own FM output (fix27 fmdump, earlier runs today, research/ant4/bimodal/d1 (private working log) d3 d4):
   - good strong windows: DC mean -9.2 or -2.9, low-passed sd ~35-37.
   - bad strong windows (d3): mean ~0.0, low-passed sd 7-12, clipping up to 3 %.
   - a weaker window (rms 9883) in the same bad run d3 is fine: mean -9.1, low-passed sd 36.
   ARGUED: a zero-mean noise-like discriminator output means no usable carrier reaches the FM demod in the strong phase
   in a bad start, at about the same input power.
10. Side finding: the number of very-high (>=25000) windows also varies per start, by build-independent bimodality: 5-20 in
    c1 c2 d2 d3 b30 e1 e3, 42-83 in the others. It does NOT track good/bad. These windows give pictures only ~15-30 % of the time.

### Hypotheses
- H1 "capture timing locks to one of two phases of the radio cycle at start": REFUTED (MEASURED, items 2 and 3).
- H2 "decoder field/line lock settles on the wrong field": REFUTED.
  - MEASURED: low-level windows of the same bad run decode at the good-run rate (item 1).
  - MEASURED: the radio's FM output is already noise before our decoder sees it (item 9).
  - ARGUED: daemon lock state cannot make the radio's output noisy.
- H3 "a start-time value differs (gain word, skip, ring pointer)":
  - REFUTED for everything we log: gain words, status, bring-up log, window size/nA, amask (items 4-6).
  - CANNOT TELL for state inside the radio that we do not log: RX DC/IQ/LO calibration done at brload, channel or filter
    used in the strong-gain phase, or the hook-side FM demod state.
- Best remaining hypothesis (ARGUED): a per-boot radio-side condition in the high-gain (0x2b) phase that removes the carrier
  from the strong windows; the low-gain phase is unaffected. Two places it could be, which the next test tells apart:
  - (a) the radio-side FM demod / hook path (software);
  - (b) the RF front end or calibration (input is noise or the carrier is out of band).
  e1 shows hsync 70-90 instead of 0, so the fault is graded, not on/off. ARGUED: that points at a continuous quantity
  (carrier-to-noise or frequency offset), not a switch.

### Cheapest live test (<100 s uptime) - ARGUED design
1. Fresh swap of fix28 (the stall_logger SLOWSTART bandaid off, SLOWFIX=0). At ~10 s, check locked/s; if >= 8/s it is good, swap again
   (7 of 18 starts were bad today, so expect ~2-3 tries).
2. On a BAD start:
   - `echo set-demod arm >> analog.cmd` for 20 s: raw I/Q goes to our ARM demod instead of the radio-side FM demod.
   - then `set-demod radio` for 20 s.
   - then dump-wintime, and score the strong windows (rms 17000-18500, or by 0x2b label) per segment.
3. Read the result:
   - strong windows decode on the arm path -> the hook/radio-side demod is at fault (fixable in software).
   - they stay noise -> RF front end or calibration.
   Uptime about 25 s bring-up + 10 + 40 + dump = ~80 s.
   Check first that set-demod arm still feeds rms/class rows in fix28 (sim/s2_sdr_daemon_fix28.c:2652).
### What the logger should save at every start (if the above is not enough)
- wt.csv (as now) plus the first 12 strong-window FM dumps (fix27 fmdump). FM mean and low-passed sd classify a start within ~1 s of the first lock.
- 2 RAW I/Q strong windows per start, so an FFT can show carrier+offset vs DC spike vs flat noise. This is NEW: it needs a fix27-style dump on the arm path.
- A 0.5 s series over the first 30 s of the RXDFE/RFIC cal words (bimodal "Next route" 1), for good and bad starts at the same times.

## Q2 fix30 vs fix28 on one antenna, good starts (MEASURED unless marked)
- Good-start pic/s:
  - fix28 a28/e2/h28: 10.42 / 10.08 / 9.91 (mean 10.14, sd 0.26).
  - fix30 b30/e3: 9.83 / 9.56 (mean 9.70, sd 0.19).
  - All fix28 mode-2 good starts today (+c3 9.89, d1 8.83): mean 9.83, sd 0.60, range 8.83-10.42.
    The fix30 runs sit inside this range.
- Reply and window: no difference. bytes 162832 and nA 162816 in both. hdr_end 37.1-37.2 vs 37.2-37.3 ms.
  dem_us 38.6-39.5 vs 38.0-39.7 ms.
  The new wt.csv columns (hold, pick, clk0/1, bad0/1) are daemon-side only, not in the reply.
- Per window: no difference. Strong-window picture share is 96-99 % in both builds. Full windows/s: 11.98 / 11.56 vs 12.31 / 12.28 / 11.68.
  Pictures per full window: fix30 0.82 / 0.83, fix28 0.85 / 0.82 / 0.85.
- One small real difference: request->header is 19.2 ms in fix30 vs 18.5-18.7 ms in fix28 (+0.6 ms per window).
  ARGUED: this is the pre-check cost. It is ~1 % of a ~50 ms request cycle and cannot make 4 %.
- The gap that exists is in windows/s (21.7 / 22.9 vs 22.7-24.9), which is driven by the empty-window count (9.7 / 11.3 vs 10.4-12.6 per s).
  That count varies per start in both builds.
- Verdict: NOISE (ARGUED from the overlap with today's same-build spread). The only measured build effect is the +0.6 ms request->header.
- To settle a 4 % gap: ~6 good starts per arm if the in-session sd is 0.26, ~25 per arm if it is 0.60 (two-sided 5 %, 80 % power).
  That is ~10 starts per arm at today's bad-start rate, interleaved in one session.
