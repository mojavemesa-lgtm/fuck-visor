# Early slow-start check (I/Q dump 0.5 s after tune), 2026-12-09

Context: own goggles, own transmitter. Receive only; the dump reads 512 KB of radio samples before the daemon starts, nothing leaves the PC/goggles.
Goal: decide "slow start" in ~1 s instead of waiting 8-20 s for the daemon's lock share. Opt-in, default off.

## Method (our own measurements: notes/research/slowstart-bandaid-1209.md)
- tools/slowstart_early.sh: in swap_daemon.sh fast path between bring-up and daemon launch, ONE dump (`s2_usb3_ctl bw 4; tune 95e; sleep 0.5; iq FILE 0x00080000 0x00103100 0x04`), adb pull, tools/txoff_fp.py -> g (I.std/Q.std), rho, circ. Prints `EARLY g= rho= circ= verdict= ms=`. ms (dump+pull+maths, whole check) = 1.05-1.11 s in all 18 starts.
- `redo` + SLOW: swap_daemon.sh exits 4 before the daemon starts; tools/slowstart_guard_v23.sh treats 4 as SLOW -> immediate redo (counts toward MAXREDO; after 3 redos the next attempt runs with early=log so it cannot loop). Log line: `verdict=SLOW action=redo early_redo=1`, and every normal line carries `early=OK|SLOW|ERR g= rho= circ= ems=`.
- Dump/pull/maths failure -> `early=ERR`, carry on to the normal late judge (not seen in 18 starts). Late lock judge unchanged.
- Enable: `SLOWSTART_EARLY=redo tools/swap_daemon.sh` (or `log`). Env only, no conf key (conf md5 stays pinned).

## Batch 1 - agreement (N=12, EARLY=log, SLOWSTART=log, TX on)
| start | early g | circ | late lock % | late verdict |
|---|---|---|---|---|
| 1,2,3,4 | 1.032 0.993 1.013 1.003 | .033 .019 .029 .006 | 100 93.3 92.3 100 | GOOD |
| 5 | **1.177** | **0.162** | **2.3** | **SLOW** |
| 6,7,8,9 | 1.003 1.000 1.000 1.002 | <=.05 | 97.5 98.4 95.5 96.4 | GOOD |
| 10,11,12 | 1.032 1.064 1.014 | .044 .065 .021 | 99.1 96.2 99.2 | GOOD |
- Good g: 0.993-1.064 (11 starts). Slow g: 1.177 (1 start). Gap 1.064..1.177, threshold = midpoint 1.12 (margin 0.056 below, 0.057 above). circ also splits (good <=0.065, slow 0.162) but only g is used. 0 false alarms, 0 misses - but only ONE slow start (slow rate 1/12, below the usual 20-40 %).
- Side effect: good starts lock 92-100 %, same as normal; wall time 25-26 s per start (the check adds ~1.1 s). No sign the dump damages the start.

## Batch 2 - redo (N=6, EARLY=redo, SLOWSTART=redo, threshold 1.12)
| start | early redos (g) | final lock % | wall s |
|---|---|---|---|
| 1 | 3 (g 1.171, 1.346, 1.423) | 98.5 (g 1.020) | 71 |
| 2-6 | 0 (g 0.977-0.990) | 99.2 96.0 95.5 96.0 97.7 | 25-26 |
- All 3 early SLOW calls were genuine-looking (g 1.17-1.42, circ 0.16-0.34); the start after them was good and the late judge agreed. No early call was proven wrong by a late lock, but redo-mode early SLOW starts never got a late lock measurement (daemon not started), so false alarms there cannot be checked; batch 1 (log) is the only paired evidence.
- Timing: start 1 took 71 s with 3 redos = ~15 s per aborted attempt + 26 s good start. A v2.2 slow attempt costs a full start (26 s) + late judge (8-20 s) + antenna sweep (batch 1 slow start 5 took 90 s wall in log mode) before it redoes, i.e. roughly 40-90 s per slow attempt vs ~15 s now: ~25-75 s saved per slow attempt. Estimated from these runs, not from a paired v2.2 slow start.

## Verdict: ADOPT-AS-OPT-IN, evidence thin (unclear on false-alarm rate)
Clean split on 1 slow vs 11 good (batch 1) plus the dualcap evidence (ANT2 g 1.16-1.33 slow vs 0.96-1.03 good, 12 starts) and 3 more slow-looking dumps in batch 2. The old objection (dump changes the start) was not seen: 17 good starts locked 92-100 %. Missing: a second slow start with a late lock to confirm, and the g 1.06/1.15 "false alarm" starts of the earlier report. Suggest 30+ more starts in `log` mode before making it default.

## Files / md5 (v2.2 untouched)
- Pinned v2.2 guard and conf unchanged: slowstart_guard.sh 3b3a7354..., slowstart.conf a82c144d... (verified after tests). STANDARDS.md not edited.
- tools/swap_daemon.sh CHANGED (not pinned in STANDARDS; behaviour identical unless SLOWSTART_EARLY=log|redo): v2.3 candidate md5 in /tmp list below.
- New: tools/slowstart_early.sh, tools/slowstart_guard_v23.sh (copy of v2.2 guard + early handling; only used when SLOWSTART_EARLY is set), tools/slowstart_early_batch.sh.
- 9a889c7f3491256b01af84f3596241ff  tools/swap_daemon.sh
- 43edc1bb3d2b9148195f24f13d998619  tools/slowstart_guard_v23.sh
- e8a5ecbec04e8bee4c809f94a116e548  tools/slowstart_early.sh

## Undo / re-run
- Undo: do not set SLOWSTART_EARLY (default). Full revert of the swap_daemon.sh edit: `git checkout 0fbb5f1 -- tools/swap_daemon.sh`.
- Goggles left on v2.2 (marker v2.2, daemon running, guard md5 verified).
- Re-run: `tools/slowstart_early_batch.sh (scratch data, not published) 12 log` (then `... 6 redo`).
- Data: (scratch data, not published) (b1, b2 results.txt; one raw example example_slow_g1.177.iq).

Reused/Adapted/New: Reused fptest dump command, txoff_fp.py, txoff_esp.py start + restore trap pattern from dualcap. Adapted v2.2 guard into slowstart_guard_v23.sh (keeps pinned md5s). New: slowstart_early.sh, slowstart_early_batch.sh.
Files made: tools/slowstart_early.sh - early check - kept | tools/slowstart_guard_v23.sh - guard with early redo - kept | tools/slowstart_early_batch.sh - live batch - kept | notes/research/slowstart-early-1209.md - this report - kept
