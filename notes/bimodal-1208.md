Copied from the working log on 2026-12-09.

# bimodal-1208: why a fresh start lands at ~8 or ~4 picture windows/s (ANT2 fixed, fix26)  (2026-12-08)

## Answer so far: WHAT differs is found, WHY it differs is NOT (NOT PROVEN cause)
Real runs compared (wt.csv, trimmed 40 s segments; scripts kept privately; 20 fresh starts
good (7.7-8.7 pic/s): fixed04, fixed04b, auto2, s4, s5, s6, d1, d2, d4, r2, r3, r4 (12)
bad (2.9-4.6 pic/s): fixed04c, auto, auto3, auto_nc1, s1, s2, s3, d3, r1 (9). (12+9=21 runs; 9 bad of 21.)
Same in good and bad (ruled out as separator): window rate (22 win/s), gain phase shares 0x0a/0x2b/0xec (~19/24/57 %), worker split, empty-window share (~48 %),
req/hdr timings d0..d5, phase_us (fit ~507.2 ms), status word, gain_word/readback, I/Q rms level per gain phase (0x2b windows ~17.2-18.1k both),
signal_db / burst_amp (random), daemon log, bring-up log, hook sha, the AUTO4 logic (auto_nc1 has no probes and is bad).
Stable inside a run (1st half = 2nd half of 40 s; one run was 100 s) -> decided at bring-up, not drifting.

## The field that separates them: hsync of the strong 0x2b-phase windows
In every run the 0x2b-phase windows (~24 % of windows) split in two groups by rms: ~25 % low-rms (~180) and ~75 % high-rms (~1750, near the RXDFE level cap).
- GOOD start: both groups give hsync 100 (picture) -> 0x2b windows ~90 % picture, plus some 0xec windows; 0x0a windows ~60 % picture.
- BAD start: low-rms 0x2b windows still give hsync 100, but ALL high-rms 0x2b windows give hsync 0-2 (cvbs 0). Table: cmp5.py output, e.g. fixed04c 0/136, auto3 3/137, s2 0/139, s3 0/141, d3 0/139 vs good 128-133/136-139.
  0x0a windows stay ~60 % picture in both, 0xec gains none -> total 4 vs 8 pic/s.
Raw proof (fix27 diag dumps, research/ant4/bimodal/d1,d3/fmdump_*.bin (private working log) = the radio's int8 FM output of strong windows):
- good (d1): line-periodic video, low-passed (16 tap) sd 37, lag-1 autocorr 0.77, skewed (sync tip p1 -94, peak p99 +67), h_gain 160-167 per window, identical window to window (static bars).
- bad (d3): low-passed sd 7-12, lag-1 0.47, symmetric noise-like (p1 -91, p99 +109, clip +-127 up to 1.7 %), h_gain 1-3. Same overall sd (~41) but the video part is gone.
So in a bad start the on-radio FM output of the high-level windows is mostly noise/clicks, not demod or daemon software (same daemon sha, same hook, same sample count).
Reading: a per-bring-up RF/AGC/FM-demod condition of the radio chip (CNR or carrier position in the 0x2b phase) that is set at bring-up and stays; a software resync cannot fix it because the radio output itself is bad.

## Not found (tried)
- r32 snapshots at +22 s of RXDFE MMIO 0x52040000-0x520411ff + 17 DTCM blocks, bad r1 vs good r2-r4 (research/ant4/bimodal/r*/peek_amask.txt (private working log)): 1089 words common; the differing ones are the known live accumulators (0x52041010-0x520410c0) and slow step counters (0x712007xx, 0x7120256c, 0x71202744 ... 0x712027xx) that differ between the 3 GOOD runs as much as vs the bad one (time-of-snapshot dependent). No config-looking word separates. Not a series, only 1 bad run: weak evidence.
- slow-state in notes/radio-gate.md/slow-state.md (private working log) is the DMA stall (seq 0-1/s), a different thing; here rate stays 22 win/s, only the video content of strong windows differs.

## Fix tried: none that works (stop rule: no cheap fix exists; no software retry can change the radio's output).
Cheap policy that follows from the data (NOT built or tested): after bring-up measure pic/s for ~10 s; if < 6, repeat the bring-up (9 of 21 starts bad, so mean ~1.8 tries; costs ~25 s per try). Or: only the PC-side tool swap_daemon.sh could loop (it already starts the daemon fresh).
Next route: (1) read the RXDFE/RFIC gain-cal words as a SERIES for one bad and one good start at identical times (0.5 s apart over 30 s) and diff by time; (2) fix27 can dump the raw I/Q (not only the demod) of a strong window to see carrier offset / clipping in bad vs good; (3) test whether set-gain/hold of the 0x2b phase changes bad starts (notes/gainhold-*.md (private working log)).

## Files
- sim/s2_sdr_daemon_fix27.c + sim/build27.sh + bin/s2_sdr_daemon.fix27 (private working log): fix26 + DIAG only: dumps first 12 windows with rms_x10>=5000 to odji/fmdump_NN.bin (16 B header rms,nA,nB,h_gain + int8). Not a fix, not for standard.
- tools/swap_daemon.sh: fix27 added to the ant4 hook/AMASK case (backup tools/swap_daemon.sh.bak-20261208-fix27; revert: cp that over).
- research/ant4/bimodal/run_n.sh (private working log) (status + wintime + fmdump per start), run_r.sh (r32 snapshot); runs s1-s6 (fix26), d1-d4 (fix27, dumps), r1-r4 (fix27, r32);
## End state
fix26 swapped back (ANT2 fixed), stall_logger restarted FIXV=fix26, pictures flow (rate.log seq rising, locked rising).

## BANDAID built (2026-12-08, not live-tested)
tools/stall_logger.sh now repeats the full swap when a start is slow (SLOWSTART lines; max 3 in a row; SLOWFIX=0 off). Measure: demod_radio_locked delta/s over sinceBU 5-15 s, threshold 8/s. Offline check on research/ant4/bimodal/{s1-s6,d1-d4}/status20+38.txt (private working log) vs wt.csv class-2 pic/s: good 10.0-10.4 locked/s (7.2-7.9 pic/s), bad 5.2-5.5 (4.0-4.2; s1 1.05, other failure) -> ratio ~1.3, pic/s<6 <=> locked/s<8. seq/s does not separate (22 win/s both). Not checked: locked/s inside sinceBU 5-15 specifically (those runs only have cumulative samples at ~+20/+38 s). Open proper fix: see "Next route" above. Undo: cp tools/stall_logger.sh.bak-20261208-slowstart tools/stall_logger.sh
