Copied from the working log on 2026-12-09.

# Dead third: fine cycle fit vs frame units (2026-12-09)

TRIED.md section 2 "UNTESTED", item 1. Offline, from existing wintime logs only (no goggles / adb / ESP32 touched).

## Verdict: FITS NONE (as a fixed integer multiple of any frame)
The cycle period is NOT constant: it differs between runs by up to 0.70 ms (1400 ppm), 30-100x the per-run error bar,
on the same goggles boot and the same clock. A frame counter (N x a crystal-timed frame) would hold to about 10 us.
So 90 x 5.634 ms cannot be exact; the near-fit in live-1208b (-64 us) was one run that happened to land close.
50 x 10.13 ms is ruled out outright: every run is 0.48 to 1.19 ms above 506.5 ms.

## Data and method
- 13 runs, all from ONE goggles boot on 12-08 (CLOCK_MONOTONIC 7969 s .. 26726 s matches PC wall time 04:36 .. 09:48),
  40-443 s each, 800-9300 windows each. Files are listed in `research/cyclefit/cyclefit.py (private working log)` (RUNS).
- Marker A: window empty (class 0) vs data (class 1/2), class 3 dropped. Marker B (fix19 onward): gain byte 3 = 0xec,
  a radio-side state read independently of our decode.
- Phase fold: for each trial period P (1 us steps) fold all windows and find the circular interval that best separates
  empty from data; best P wins. Error: cycle-block bootstrap (optimistic; see caveats). Cross-check: least squares on
  rising edges (last empty -> first data), as in `tools/wintime_report.py`, with a formal error from the residual rms.

## Results (period in ms; fold +- bootstrap; edge-LS +- formal)
```
run    span   fold(empty)          fold(gain=ec)        edge-LS               P/90 (us)  minus 90x5633.92
r1      91 s  506.9918 +-0.0032    -                    506.9958 +-0.0213     5633.24     -61 us
on1*   242 s  507.0494 +-0.0116    -                    507.0426 +-0.0959     5633.88      -3 us
on2*   256 s  506.9764 +-0.0113    -                    506.9694 +-0.0382     5633.07     -76 us
off2   185 s  506.9917 +-0.0014    -                    506.9927 +-0.0052     5633.24     -61 us
off3   112 s  507.1123 +-0.0120    -                    507.1137 +-0.0179     5634.58     +60 us
fix19  120 s  507.2097 +-0.0082    507.2047 +-0.0098    507.2132 +-0.0116     5635.66    +157 us
fix22#  39 s  506.9923 +-0.0035    507.1583 (plateau)   507.3288 +-0.0960     5633.25     -60 us
so1    129 s  507.1018 +-0.0118    507.1683 +-0.0102    507.1373 +-0.0151     5634.46     +49 us
so2    443 s  507.6940 +-0.0040    507.6940 +-0.0062    507.6890 +-0.0023     5641.04    +641 us
so3    104 s  507.2800 +-0.0123    507.2945 +-0.0149    507.2850 +-0.0160     5636.44    +227 us
ant3    93 s  507.6467 +-0.0163    507.6467 +-0.0173    507.6737 +-0.0176     5640.52    +594 us
ant4B   92 s  507.4933 +-0.0176    507.4503 +-0.0136    507.4223 +-0.0230     5638.81    +440 us
pp30    73 s  507.1847 +-0.0134    507.1927 +-0.0121    507.2287 +-0.0461     5635.39    +132 us
* WAIT_ACTIVE on (few clean edges). # 39 s only, methods disagree: low weight.
all runs: mean 507.21 ms, run-to-run sd 0.25 ms, range 506.98 .. 507.69 ms
```
- The two independent markers (empty windows and the 0xec gain state) agree within errors in every run where both
  exist, and edge-LS agrees with the fold. So the run-to-run differences are real, not a method artefact.
- so2 vs off2: 0.70 ms per cycle difference, which over 400 cycles is 280 ms of accumulated phase; window
  quantisation (about +-15 ms per edge) cannot produce that.
- Within one run the period also wanders: 40-cycle chunks of so2 give 507.2 .. 508.3 ms (each +-0.07..0.3 ms), off2
  506.8 .. 507.4 ms. Chunk errors are probably optimistic (quantisation errors are correlated), so read this as
  "likely wanders", not proven.
- Lowest value: r1 and off2 (15 min apart, same daemon set-up) both give 506.992 ms to 1 us (on2 506.976). The period
  never goes below about 506.98 ms. That looks like a floor plus added delay, see Implication.

## Dead-window edges and length
- Empty-window span per cycle (fold): 143-157 ms; add about one capture (16 ms) for the true gap: about 160-172 ms,
  i.e. near one third and near 169 ms, but only to +-10 ms. The 0xec gain state lasts 186-208 ms.
- Window timing resolves an edge to about one window (16-32 ms), 3-5x coarser than a 5.6 ms frame, so the edges
  cannot test ANY frame unit. Dead length vs 30 x 5.634 = 169 ms: consistent, not proven.

## Clock drift (goggles vs PC)
- All times are the goggles' own CLOCK_MONOTONIC (daemon `clock_gettime`), so the PC clock does not enter the fit.
- Tried to measure goggles-vs-PC rate from the 10 s snapshot pulls in live1208b (max t_hdr vs PC file mtime, runs
  r1/on1/on2/off2/off3): jitter 100-180 ms per point (adb dump + pull latency), rate error several 100 ppm. Harmless,
  just too noisy. Retry if needed with paired `adb shell cat /proc/uptime`-style stamps taken back to back with PC time.
- From memory, unchecked: the SoC timer runs off a crystal (+-20..50 ppm, i.e. +-10..25 us on 507 ms); Linux can slew
  CLOCK_MONOTONIC by at most about 500 ppm through adjtimex. A clock error could thus shift a single run's period by tens
  of us (enough to blur the -64 us question), but not cause a 1400 ppm run-to-run spread on one boot.

## Implication for the source
- Not a free-running link frame counter: that would be constant to ppm, and any frame would show as a constant P.
- Fits a software or re-armed timer better: a nominal period plus a variable delay per cycle (e.g. a timer re-armed
  after its handler runs, or a sleep plus work). Guess, not proven: ~500 ms timer + ~7 ms work, or 90 frames + slips.
  The 506.99 ms floor = 90 x 5633.24 us, which is 120 ppm below the Open8030 AR8030 frame (5633.92 us); that is too far
  for crystal error, so even the floor is not a clean 90-frame match. NOT PROVEN either way.

## Cheapest next test
1. Free, offline (TRIED item 7): search the radio firmware (firmware-image analysis omitted from the public notes) for a ~500 ms /
   507 ms timer constant (500, 500000, 0x1f4, 0x7a120, 507) next to the scan/gain-table code, and see whether it is
   re-armed relative (adds handler time) or absolute.
2. One live run, no new build, when the soak test is over: log wintime while loading the goggles CPU (busy loop) for
   60 s, then idle for 60 s. If the period shifts with load, the timer lives on the CPU side and is software.

## Files
```
research/cyclefit/cyclefit.py (private working log)   per-run fold + edge-LS fit (Adapted from tools/wintime_report.py edges/fit)
research/cyclefit/resid.py (private working log)      40-cycle chunk periods from edge-LS
research/cyclefit/seg.py (private working log)        60 s segment folds (see below)
run: python3 -I research/cyclefit/cyclefit.py (private working log)   (about 30 s)
```
What failed (both harmless, retryable): (1) goggles-vs-PC drift from file mtimes, too noisy (above). (2) seg.py scans
only +-0.4 ms around 507.2 ms, so 60 s segments whose period sits near the scan edge came out clipped (507.61, 506.96)
and its bootstrap gave +-0.000 plateaus; resid.py (edge-LS per 40 cycles) used instead. Fix: centre the scan on the
run's own period before reusing seg.py.
