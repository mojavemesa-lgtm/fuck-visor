Copied from the working log on 2026-12-09.

# settlegap: why "decoder fps" fell 6-8 % while locked fps rose 11 % (2026-12-09, offline helper)
Desk work only: goggles, adb and ESP32 untouched (the soak was running). Inputs: research/settlegap-live-1208.md, (private working log)
notes/stall_log/rate.log, (private working log) sim/s2_sdr_daemon_fix30.c, sim/hook_m7pick/hook_m7pick.c, sim/patches/stallrc-1208-arm-settle-gap.patch,
Raw data kept privately (per-window timing, fix23, plain hook).
Numbers: `python3 -I research/settlegap/split.py (private working log) LABEL WINDOWS...` (output saved in research/settlegap/split.txt (private working log)).
`recall "decoder frames vs locked frames"` found no earlier definition of these counters, so they are defined from the code below.

## Verdict: 6 % IS JUNK, NOTHING TO DO
The "decoder frames" that went away are empty and coasted windows. Picture windows went UP. The wait itself costs about 1 % of
wall time, and that time falls into windows that come back empty anyway. No cheaper wait is known that keeps the cure. No new
variant was built.

## What the counters count (fix30 + m7pick, cmd 18)
- rate.log `frames` = `demod_radio_frames` = `g_rad_n`: +1 for EVERY cmd-18 reply, including 16-byte empty ones
  (`s2_sdr_daemon_fix30.c:1729`; logger reads it at `tools/stall_logger.sh:30`). It is a WINDOW count, not a picture count.
- rate.log `locked` = `g_rad_ok`: window with >= 20 new H-syncs (`:1750`). This is the real picture count.
- `coasted` = `g_coast_n`: window that had baseband (nA > 0) but did not lock; decoder state restored (`:1756`).
- So empty windows = frames - locked - coasted. A window is empty when the M7 finds rms_x10 < 80 and sends no baseband
  (`hook_m7pick.c:846`).
- rate.log `seq` = canvas header seq (`stall_logger.sh:27`) = the daemon's own `frames` variable, passed as seq to
  `render_canvas` (`:1149-1156`, `:1860/1874/1886`) = frames SHOWN. Windows with rms_x10 < 50 inside the 350 ms holdover are
  not shown; the worker asks for a 5 ms sleep instead (`:1867-1871`, slept at `:2874`).
- Every window captures the same 0x1e0000 B = 245,760 pairs = 16.0 ms at 15.36 MS/s (`hook_m7pick.c:797`, `:1731`).
  Window cost (fix23 wt.csv medians, r1-r3): picture ~65 ms, coasted ~72 ms, empty ~18.4 ms.

## The split (running fps, sinceBU >= 20; per second)
```
                 windows  = locked + coasted + empty   empty %  locked/nonempty  shown(seq)  seq/windows  period
m7pick live       23.95     10.50    0.97    12.47     52.1      91.5 %           14.41       0.60        42.8 ms
m7pick logs       23.56     10.49    0.92    12.15     51.6      92.0 %           16.34       0.69        42.5 ms
settlegap         22.08     11.77    0.28    10.02     45.4      97.7 %           21.97       1.00        46.8 ms
settlegap - live  -1.87     +1.27   -0.69    -2.45
```
- 10-minute blocks over the whole night (same script, inline run) step EXACTLY at the swaps: seq/windows is 0.59-0.75 in
  every m7pick block (22:10-23:30, 00:20, 00:30) and 0.97-1.00 in every settlegap block (23:40-00:10, 00:40). Empty/s steps
  12.0-12.6 -> 9.8-10.3, coasted/s 0.7-1.1 -> 0.23-0.34, locked/s 10.3-10.9 -> 11.65-11.92. Same ESP, gain 17, antenna 2.

## Q1: are "decoder frames" partly junk? YES; the drop is junk, and the gain is real
- 45-52 % of "decoder frames" are empty windows with no baseband at all; another 1-4 % are coasted (no picture).
- The whole drop is junk: empty -2.45/s plus coasted -0.69/s = -3.14/s, while locked +1.27/s. Net -1.87/s windows.
- Picture output over the running time: +12 % (10.50 -> 11.77/s). Over wall time +55 % (7.57 -> 11.70), because no stall time.
- Strong hint that plain m7pick makes "half-empty" junk captures (likely, not proven per window):
  - Under m7pick ~9.5 windows/s (23.95 - 14.41) have rms_x10 < 50 and are not shown. Under settlegap only ~0.1/s.
    Settlegap's empties sit at 50-79, the normal noise floor. A capture reading BELOW the noise floor has fewer real samples
    in it: a capture whose DMA did not run for its whole 16 ms. That is what an un-settled latch release would do.
  - Fewer empties (-20 %) than a 0.9 ms wait can explain (-5 %), coasted -70 %, locked/nonempty 91.5 -> 97.7 %: some windows
    that m7pick ruined now come back as pictures.
  - Older plain-hook runs agree: r1 and r3 (both stalled) have 342 and 392 empties at rms 40-49. r2 (446 s, never stalled) has
    only 28. Per-decile counts show no steady rise toward the stall, so this is a per-window effect, not a run-up.
  - NOT checked: a per-window dump (`set-wintime-dump 2`, as in stall-onset/run.sh) under both blobs. That would prove it. It needs
    the goggles, so it was not done.

## Q2: does the wait cost real captured time? About 1 %, all in dead windows
- The wait only runs when an arm comes < 2 ticks after the last freeze (patch hunk at `hook_m7pick.c:551-566`; the freeze tick
  is stored at `:620`). That means after every empty window, ~10.0/s.
- It holds until tick freeze+2. Freeze phase is uniform in the tick, so the release comes on average 1.5 ms (1-2 ms) after the
  freeze. The arm normally comes ~0.57 ms after the freeze (median end -> next request, r1-r3 wt.csv, post-empty). So the
  added dead time is ~0.9 ms (0.4-1.4 ms) per post-empty arm.
- 10.0/s x 0.9 ms = ~9 ms per second = ~0.9 % of wall time = ~0.2 windows/s of the 1.87/s drop.
- The rest is the MIX: more windows are pictures (65 ms) and fewer are empties (19 ms). Check with the counters only:
  solve 11.47 Tp + 12.47 Te = 1000 ms (m7pick) and 12.05 Tp + 10.02 (Te + 0.9) = 1000 ms (settlegap):
  Tp = 66 ms, Te = 19.3 ms. That matches the measured 65 / 18.4 ms. So the window period rose 42.8 -> 46.8 ms because windows
  got longer (more pictures), not because the hook got slower.
- Captured time: all windows 383 -> 353 ms/s (-7.8 %). But windows with baseband 183 -> 193 ms/s (+5 %), locked windows
  168 -> 188 ms/s (+12 %). The lost capture time is all in windows that come back empty.
- Fine print: the m7pick rf_mute sleeps (9.5/s x 5 ms) are mostly hidden behind the presend capture (`:1775`). This was not
  measured; it does not change the result.

## Q3: a cheaper wait? None that keeps the cure. Nothing to win back.
- The most any wait change could win back is the wait itself, ~0.9 % (~0.2 windows/s, ~0.1 picture/s). The other ~5-7 % is
  junk that SHOULD stay gone.
- Shorter wait, `VTASK_DELAY(1)` or "only wait when d == 0": it releases at tick freeze+1, which can be microseconds after the
  freeze, so there is no whole 1 ms tick with DUMP_CTL = 0. That is exactly the old race (review `stall-rootcause-review-1208.md (private working log):91`).
  It would save ~0.5 ms x 10/s = 0.5 % and put the cure at risk. Not built.
- Poll a "stopped" flag: none is known on G3 (review :92-95). desc+0x9c bit 5 is an N3 address, still unverified on G3. Needs a
  live read first, and could save at most the same ~0.9 %. Not built.
- Overlap the wait with useful work, for example running the next window's set-up writes before the release: the release must
  come before those writes (`hook_m7pick.c:556-565` order), so nothing useful fits there. Not built.

## Not proven / open
- The "half-empty capture" link (rms < 50 windows = a short or late DMA) rests on the 10-minute counters and the older r1-r3
  dumps, not on a per-window dump under each blob. One 2-minute `set-wintime-dump 2` per blob would settle it.
- Earlier blocks on 12-08 (06:50-07:30, 09:30-10:30) show seq/windows 0.70-0.88 and 03:40-05:00 shows 1.00. Which hook ran
  then was not checked.

## Files
- New: this note; `research/settlegap/split.py (private working log)` (counter split by sinceBU bin); `research/settlegap/split.txt (private working log)` (its output).
- Changed: `research/settlegap/analyze.py (private working log)` last line: `main()` -> `if __name__ == "__main__": main()` so split.py can import it.
  Output unchanged.

## Reused / Adapted / New
- Reused: analyze.py parsing (secs, fix_midnight); the review's tick model and its verdicts on the shorter wait and the flag poll;
  r1-r3 wt.csv.
- Adapted: analyze.py's running-fps pair filter, extended with coasted, empty, seq, period and hdr_wait.
- New: the counter definitions from the code, the seq/windows step at each swap, the mix-shift solve, and the captured-time numbers.
