# Slow-start antenna sweep, live round (2026-12-09)

Context: our own Goggles 3 analog video add-on (receive only), own colour-bar transmitter at 5584 MHz. Only the PC-side guard changed; hooks, daemon and goggles files untouched. We approved this live round (about ten restarts).

## Question
In a slow start (radio locks ~1-30 % instead of ~97 %), are all four antennas bad, or is one clean?

## What was built (guard v2.2, tools/slowstart_guard.sh)
On a SLOW verdict, before the redo: for ANT0..ANT3 send `set-amask 0x01/0x02/0x04/0x08` (bit n = ANT n; ANT2 = 0x04 is the default), 1 s settle + one 5 s lock window (same `sample` counters as the guard), log lock% and signal. If an antenna is >= 85 % it is also held 30 s (six windows, `hold30_aN=`). Then `set-amask 0x04` is sent back and read back from the daemon's peek.txt line "amask applied to capture request = 0x00000004" (one retry; `restore=ok|FAILED`).
Log names are a0..a3 = ANT0..ANT3 (the brief said a1..a4; our "antenna 2 = 0x04" is the ANT index, so I kept the daemon's numbering to avoid an off-by-one). Off switch: `SLOWSTART_ANTSWEEP=off` or ANTSWEEP=off in slowstart.conf.
Summary: `tools/slowstart_summary.py` (and so `slowstart_pull.sh`) prints `ANTSWEEP:` counts and a `SWEEP` line per swept slow start.

## Live results (plain `tools/swap_daemon.sh` start-ups, 3 runs = 5 start-ups incl. 2 guard redos; 2 natural slow starts caught)
| slow start | lock at judge | ANT0 | ANT1 | ANT2 (default) | ANT3 | 30 s hold of clean ANT3 | default restored |
|---|---|---|---|---|---|---|---|
| 11:20:46 | 1.0, 2.6 % | 94 % | 0 % | 27 % | 99 % | 97,101,99,97,98,99 | ok |
| 11:22:40 | 3.4, 1.7 % | 94 % | 92 % | 14 % | 98 % | 100,97,97,96,97,97 | ok |
Signal (dB, ANT0..3): -40,-38,-38,-44 and -43,-38,-38,-44. Both redos then came up GOOD (95 %, 98.5 %).
Before the round, a manual sweep on a good start (daemon healthy): ANT0 89, ANT1 3, ANT2 95, ANT3 96 %.

## Verdict
Antenna 3 clean, lock 98-99 % (stays 96-101 % over 30 s); antenna 0 also clean (94 %) in both. NOT all antennas slow. The default ANT2 stayed slow (14-27 %) in both, so the slow start looks tied to the chain that was selected at start-up. ANT1 is unreliable in every sweep (0, 92, 3 %), including a good start: not a clean fallback.

## Caveats
- Only 2 slow starts. The sweep runs ~25 s after the start, and switching the mask itself might clear the slow state (the ANT2 window inside the sweep stayed slow, which argues against that, but it is not proven).
- Not tested: staying on ANT3 from the start (does a start-up on 0x08 ever come up slow?). This is the obvious next test.
- The sweep adds ~30 s (about 60 s with the 30 s hold) to every slow start.

## Version / undo
v2.2 = v2.1 + antenna sweep (same hook and daemon). Pinned in bin/standards/v2.2/ and STANDARDS.md (guard md5 3b3a73540b46426b2ce2dcaf9207d3f8, conf md5 a82c144dd4e812ccd5369713f6401f76). Default is v2.2; goggles marker v2.2, guard ON, daemon pid 12072 on ANT2 (mask read back 0x04).
Undo: `git revert` the v2.2 commit, or sweep off only: `SLOWSTART_ANTSWEEP=off`. Goggles log backups: /data/local/tmp/slowstart.log.bak-1209, .bak-1209b.

Reused/Adapted/New: reused `sample`, lock-window maths, `logline`, standards flow; adapted summary parser; new `antsweep()`, amask readback.
Files made: tools/slowstart_guard.sh (changed), tools/slowstart.conf, tools/slowstart_summary.py, bin/standards/v2.2/ - kept; (scratch data, not published) - kept (live-round loop).
