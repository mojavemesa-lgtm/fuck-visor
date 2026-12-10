# Slow-start switch: use a clean antenna instead of redoing the start-up (SLOWSTART_EARLY=switch), 2026-12-09

Context: our own Goggles 3 analog video add-on (receive only), own colour-bar transmitter at 5584 MHz. Nothing leaves the PC/goggles. Opt-in, default off; the pinned v2.2 files are untouched.

## Method (values from our own reports: notes/research/slowstart-early-1209.md, notes/research/slowstart-antsweep-1209.md)
- tools/slowstart_early.sh, MODE=switch: the usual early dump on mask 0x04 (ANT2). If g or 1/g > GMAX 1.12 (SLOW): ONE more dump on 0x08 (ANT3, radio already tuned, ~0.25 s), same fingerprint + threshold; if it passes the daemon is started with AMASK 0x08. Else dump 0x01 (ANT0). If none passes: exit 4 = normal early redo (in guard log mode: no redo, daemon starts on ANT2, logged `switch=none`).
- tools/swap_daemon.sh: hook accepts `switch`; the mask the check wrote (SS_EARLY_AMASK_FILE) replaces AM before the daemon's set-amask + set-mode lines. Behaviour with SLOWSTART_EARLY unset is unchanged (the hook condition and guard choice only add the word `switch`).
- tools/slowstart_guard_v23.sh: keeps `switch` in log mode (a switch is not a redo), exports SS_EARLY_NOREDO in log mode, makes an antsweep restore go back to the switched mask, and (test option SLOWSTART_SWITCH_HOLD30=on) samples the lock 30 s (6 x 5 s windows, same sample() counters as the guard) after the late judge on a switched start -> `hold30_sw=`. Late judge unchanged (truth check on the antenna in use).
- Log fields on the guard line: `early=SWITCH g2=.. ant=3 g3=.. g0=- ems=..`. Every branch prints and logs the antenna and why.
- Test-only env SS_EARLY_FORCE_SLOW=1 pretends the ANT2 dump was slow (smoke).
- Batch: tools/slowstart_switch_batch.sh OUTDIR N (TX on, SLOWSTART_EARLY=switch, SLOWSTART=log, hold30 on, trap restores plain v2.2). Data: (scratch data, not published) (b1/results.txt, raw .iq removed after the run; smoke/).

## Smoke (1 start, forced flag, but the ANT2 dump was truly slow anyway)
g2=1.394 -> SWITCH ANT3 g3=1.046 -> late lock 98.4 %, hold30_sw 98,95,99,95,99,95; peek confirmed mask 0x08.

## Batch b1: 20 start-ups, TX on, 12:04-12:17
Columns: early g on ANT2 (0x04) | switched | antenna | its g | late lock % (verdict) | hold-30 locks (5 s windows) | start seconds (swap start to return, hold excluded; wall incl. hold ~57)
| start | g(0x04) | switched | antenna | g3 | late lock | hold-30 | start s |
|---|---|---|---|---|---|---|---|
| 1 | 0.960 | no | ANT2 | - | 97.6 GOOD | - | 26 |
| 2 | 1.000 | no | ANT2 | - | 95.4 GOOD | - | 26 |
| 3 | 1.005 | no | ANT2 | - | 93.5 GOOD | - | 26 |
| 4 | 1.137 | SWITCH | ANT3 | 1.012 | 97.6 GOOD | 96,97,98,96,97,97 | 26 |
| 5 | 0.956 | no | ANT2 | - | 97.6 GOOD | - | 25 |
| 6 | 1.186 | SWITCH | ANT3 | 1.014 | 95.6 GOOD | 96,96,97,99,96,98 | 26 |
| 7 | 0.985 | no | ANT2 | - | 97.8 GOOD | - | 25 |
| 8 | 1.004 | no | ANT2 | - | 98.5 GOOD | - | 25 |
| 9 | 1.050 | no | ANT2 | - | 96.5 GOOD | - | 25 |
| 10 | 1.010 | no | ANT2 | - | 96.4 GOOD | - | 26 |
| 11 | 1.000 | no | ANT2 | - | 96.9 GOOD | - | 26 |
| 12 | 1.000 | no | ANT2 | - | 98.7 GOOD | - | 25 |
| 13 | 0.957 | no | ANT2 | - | 98.5 GOOD | - | 25 |
| 14 | 1.002 | no | ANT2 | - | 99.3 GOOD | - | 26 |
| 15 | 1.005 | no | ANT2 | - | 98.5 GOOD | - | 26 |
| 16 | 1.029 | no | ANT2 | - | 96.9 GOOD | - | 26 |
| 17 | 1.176 | SWITCH | ANT3 | 0.996 | 98.5 GOOD | 94,96,97,97,96,97 | 26 |
| 18 | 0.976 | no | ANT2 | - | 97.4 GOOD | - | 25 |
| 19 | 1.118 | no | ANT2 | - | 4.3,6.7 SLOW | (antsweep a0=89 a1=1 a2=17 a3=100; hold30_a3=98,98,95,94,96,97) | 90 |
| 20 | 0.999 | no | ANT2 | - | 96.8 GOOD | - | 25 |
Start 19 wall = 90 s: guard log mode, late SLOW, antsweep + hold30_a3 run by the v2.2 sweep code (a3 = 100 %). Daemon peek showed the expected mask after every start (0x08 on the 3 switched starts, 0x04 otherwise).

## Findings
- 5 slow starts in 20 (+1 in the smoke). 4 of 6 detected early; all 4 switched to ANT3 on the first try (g3 0.996-1.046, ANT0 never needed). Switched locks 97.6, 95.6, 98.5 % (+98.4 smoke); hold-30 all 94-99 %, no dip. 4/4 rescued, 0 redo, 0 restart.
- False switches: 0 (15 good starts, g 0.956-1.050, locks 93.5-99.3 %, none switched, none harmed; dump on good starts costs nothing extra).
- MISS: start 19, early g=1.118 (0.002 under GMAX 1.12) but circ=0.162 (slow starts so far circ 0.158-0.340, good <= 0.112 in 36 good dumps incl. batch 1+2) -> late lock 4-7 %, antsweep a3=100 %, hold 94-98 %. A switch would have worked; the threshold missed it. Not changed here (brief says deviate only with reason; one example). Suggest next: SLOW if g > 1.12 OR circ >= 0.14, then re-run 30+ starts.
- Cost of switch: early check 1.29-1.36 s instead of 1.06-1.12 s (+0.25 s); start-up total unchanged (25-26 s). Saved vs now: an early redo is ~15 s per attempt (3 redos + good = 71 s in early batch 2 start 1); a late redo costs the 8-20 s judge plus a ~25 s restart, up to ~90 s. Switch = about 15-60 s saved per detected slow start.
- Side effect to know: signal level on ANT3 is -51 dB vs -38 dB on ANT2 (same TX, lock still 95-99 %). A switched start runs on ANT3 until the next start-up (the daemon is not told to go back; flight use with a real link may prefer a recheck).
- Cause is still unknown (chain-specific, per start); this is a BANDAID that avoids the slow chain, not a fix.

## Verdict: ADOPT AS OPT-IN (switch), threshold needs the circ rule
4 of 4 detected slow starts rescued, no false switch in 15 good. One miss at the threshold edge. Evidence: 5 slow starts total. Do not make default before the circ rule is added and ~30 more starts show 0 misses/false switches.

## Undo / re-run
- Undo: do not set SLOWSTART_EARLY (default off). Revert code: `git checkout d4ec8d3 -- tools/slowstart_early.sh tools/swap_daemon.sh tools/slowstart_guard_v23.sh` (and delete tools/slowstart_switch_batch.sh).
- Goggles verified on v2.2 after the batch (marker v2.2, daemon running, mask 0x04). Pinned md5 verified: slowstart_guard.sh 3b3a73540b46426b2ce2dcaf9207d3f8, slowstart.conf a82c144dd4e812ccd5369713f6401f76 (match STANDARDS.md).
- Re-run: `tools/slowstart_switch_batch.sh (scratch data, not published) 20`.
- Use: `SLOWSTART_EARLY=switch tools/swap_daemon.sh` (MODE=redo: if no antenna passes, normal early redo).

Reused/Adapted/New: Reused early dump + txoff_fp + threshold, guard sample()/hold30 loop, batch restore trap. Adapted slowstart_early.sh (dump function + switch), swap_daemon.sh hook, guard v23. New: slowstart_switch_batch.sh.
Files made: tools/slowstart_switch_batch.sh - live switch batch - kept | notes/research/slowstart-switch-1209.md - this report - kept


---
# Round 2 (2026-12-09 12:20-12:38): circ trigger added, 30 starts, switch mode

Context: our own Goggles 3 analog receive add-on, own colour-bar transmitter at 5584 MHz; nothing leaves the PC/goggles; opt-in (SLOWSTART_EARLY=switch), default off, v2.2 restored at the end.

## Change (commit 1af63be, tools/slowstart_early.sh only)
- Second SLOW trigger on the ANT2 (0x04) dump: `circ >= CMAX (0.14)`, OR'd with the old `g or 1/g > GMAX (1.12)`. GUARD: comment sits next to GMAX/CMAX in the script.
- Threshold evidence (circ = |mean(x*x)|/mean(|x|^2), same dump, TX on), all early/switch batches before round 2:
  - good starts (33 dumps: early b1 11, early b2 6, switch b1 16; the missed slow start excluded): circ 0.001-0.112; all but one <= 0.065. The one outlier 0.112 (switch b1 start 10, g 1.010, rho +0.112) was good.
  - slow starts: 0.158, 0.162, 0.162 (the missed start 19), 0.289, 0.340 (5 with a logged circ; 3 more slow dumps in switch b1 had g 1.137-1.186 and no circ logged).
  - gap 0.112 .. 0.158; 0.14 = margin 0.028 above worst good, 0.018 below weakest slow (midpoint would be 0.135). Not lower, because 0.112 already seen in a good start.
  - Round 2 adds 23 good dumps (circ 0.001-0.022; worst good of 56 stays 0.112) and 7 slow dumps (circ 0.161-0.420): the gap held (0.112 .. 0.161), weakest slow of the 9 with a logged circ is 0.158.
- Switch targets (ANT3/ANT0) are judged on g only. Reason: in the dual capture of, ANT3 circ was 0.14-0.23 even in good starts, so a circ rule on the target would reject good antennas. Their circ is logged now (c3/c0). Round 2 single-chain ANT3 dumps: circ 0.013-0.035 (7 values), g 0.969-1.016, so a circ rule on targets would also have worked in single-chain dumps; not added (no need, the late judge is the truth check).
- Log fields now: `early=SWITCH g2= c2= trig=g|circ|g+circ ant= g3= c3= g0= c0=`; OK lines show `trig` only when SLOW.

## Round 2 table (30 starts, TX on, SLOWSTART=log + hold30; PEEK = mask the daemon applied)
Early = ANT2 dump g / circ. lock = late judge lock %. hold30 = 6 x 5 s lock % after the late judge (switched starts only). wall = seconds per start (switched starts include the 30 s hold).

| # | early (ANT2) | trigger | applied mask | late lock | hold30 | wall s |
|---|---|---|---|---|---|---|
| 1 | g=0.998 c=0.002 | - | 0x04 | 98.1 GOOD | - | 25 |
| 2 | g=1.556 c=0.416 | g+circ -> ANT3 g3=0.999 c3=0.018 | 0x08 | 97.8 GOOD | 96,95,97,97,97,96 | 58 |
| 3 | g=1.002 c=0.003 | - | 0x04 | 99.2 GOOD | - | 25 |
| 4 | g=1.001 c=0.001 | - | 0x04 | 91.7 GOOD | - | 26 |
| 5 | g=1.000 c=0.005 | - | 0x04 | 98.5 GOOD | - | 25 |
| 6 | g=0.998 c=0.004 | - | 0x04 | 93.7 GOOD | - | 25 |
| 7 | g=1.000 c=0.001 | - | 0x04 | 95.5 GOOD | - | 26 |
| 8 | g=1.001 c=0.002 | - | 0x04 | 96.2 GOOD | - | 26 |
| 9 | g=0.999 c=0.003 | - | 0x04 | 98.4 GOOD | - | 26 |
| 10 | g=1.002 c=0.006 | - | 0x04 | 99.1 GOOD | - | 26 |
| 11 | g=0.998 c=0.010 | - | 0x04 | 97.7 GOOD | - | 25 |
| 12 | g=1.004 c=0.005 | - | 0x04 | 100.0 GOOD | - | 25 |
| 13 | g=0.981 c=0.022 | - | 0x04 | 94.2 GOOD | - | 26 |
| 14 | g=1.547 c=0.420 | g+circ -> ANT3 g3=0.995 c3=0.013 | 0x08 | 94.9 GOOD | 98,98,96,95,98,96 | 57 |
| 15 | g=1.096 c=0.274 | circ only -> ANT3 g3=1.016 c3=0.030 | 0x08 | 97.9 GOOD | 95,100,97,98,99,97 | 57 |
| 16 | g=1.001 c=0.002 | - | 0x04 | 96.4 GOOD | - | 25 |
| 17 | g=1.003 c=0.003 | - | 0x04 | 98.4 GOOD | - | 26 |
| 18 | g=0.999 c=0.004 | - | 0x04 | 97.8 GOOD | - | 25 |
| 19 | g=1.004 c=0.009 | - | 0x04 | 95.7 GOOD | - | 26 |
| 20 | g=1.000 c=0.006 | - | 0x04 | 97.8 GOOD | - | 26 |
| 21 | g=1.002 c=0.005 | - | 0x04 | 96.5 GOOD | - | 25 |
| 22 | g=0.998 c=0.002 | - | 0x04 | 98.6 GOOD | - | 25 |
| 23 | g=1.096 c=0.209 | circ only -> ANT3 g3=1.012 c3=0.013 | 0x08 | 97.0 GOOD | 97,98,95,90,97,97 | 57 |
| 24 | g=1.301 c=0.258 | g+circ -> ANT3 g3=1.016 c3=0.023 | 0x08 | 99.3 GOOD | 96,98,98,95,98,98 | 57 |
| 25 | g=1.366 c=0.302 | g+circ -> ANT3 g3=0.994 c3=0.027 | 0x08 | 97.8 GOOD | 100,95,96,98,97,98 | 56 |
| 26 | g=1.006 c=0.006 | - | 0x04 | 95.9 GOOD | - | 25 |
| 27 | g=1.174 c=0.161 | g+circ -> ANT3 g3=0.969 c3=0.035 | 0x08 | 97.2 GOOD | 96,97,95,96,97,99 | 58 |
| 28 | g=1.000 c=0.002 | - | 0x04 | 98.5 GOOD | - | 25 |
| 29 | g=0.997 c=0.003 | - | 0x04 | 94.8 GOOD | - | 25 |
| 30 | g=0.993 c=0.011 | - | 0x04 | 96.1 GOOD | - | 26 |

## Counts
- Slow starts (ANT2 dump clearly slow): 7 of 30 (23 %). Caught: 7 of 7. By trigger: g+circ both 5 (starts 2, 14, 24, 25, 27), circ only 2 (starts 15 and 23, g 1.096 each, below GMAX), g only 0. So the new circ trigger caught 2 starts the old rule would have missed (same kind as the earlier miss).
- Switch target: ANT3 every time (7/7, g3 0.969-1.016); ANT0 never needed. Locks after switch 94.9-99.3 % (all GOOD), applied mask confirmed 0x08 by the daemon peek in all 7.
- Holds (30 s, 6 windows each, 42 windows): all >= 90 % (lowest 90 in one window of start 23, otherwise >= 94); no hold collapsed.
- False switches: 0 (23 non-switched starts all had circ <= 0.022 and g 0.981-1.006; every switch had circ >= 0.161 and g3 ~1.0). Strictly, a false switch cannot be proven or excluded from a single start, because the start is not repeated on ANT2; judged by the fingerprint being 1.4x-3x above the worst good ever seen (0.112) plus the earlier dualcap result.
- Misses: 0 (all 23 non-switched starts locked 91.7-100 %, late verdict GOOD; no slow start went through).
- Cost: switched start +0.25 s check time; total start 26 s unchanged. ANT3 signal level about -51 dB vs -38 dB on ANT2 (same TX) - the known side effect.
- Stop rule: no adb drop, daemon always started (rc=0 on 30 of 30).

## Cumulative (switch mode, both batches, 50 starts)
Switch-mode slow starts: 5 in b1 (4 caught, 1 missed) + 7 in round 2 (7 caught) = 12, 11 caught live; the b1 miss (circ 0.162) would be caught by the new rule. All 12 slow dumps with a logged circ (9 of them logged; 3 early-b1/b2 style values are in the 0.158-0.420 range) are >= 0.158, and 0 of 56 good dumps are >= 0.113.

## Verdict: READY AS THE DEFAULT, with caveats
Yes for the test setup (strong close TX, default antennas): 7 of 7 caught, 0 false switches, 0 misses, locks 95-99 % at the switched antenna, 30 s holds stable. Caveats: (1) the thresholds were tuned on this one transmitter/position; a weak real link could move circ/g (not tested - this rule would need a re-check with an over-the-air signal); (2) the switched antenna ANT3 is 13 dB weaker (-51 vs -38 dB) - fine on the bench, may matter with a real link; (3) the rule is still a BANDAID (the cause of the slow chain is unknown); (4) the 9 slow dumps with a logged circ are all >= 0.158 while the worst good is 0.112 (one outlier; others <= 0.065), so the circ margin is 0.018 on the slow side: keep the log lines (`early=...`) so a drift shows up. Before flipping the default, wire it in as `SLOWSTART_EARLY=switch` in tools/slowstart.conf only after we agrees; STANDARDS.md not edited, nothing made default here.

## Files / undo
- v2.2 restored at the end of the batch (batch trap): marker v2.2, daemon running, mask 0x04. Pinned md5 verified: tools/slowstart_guard.sh 3b3a73540b46426b2ce2dcaf9207d3f8, tools/slowstart.conf a82c144dd4e812ccd5369713f6401f76 (match STANDARDS.md).
- Undo of the code change: `git revert 1af63be` (or `git checkout 4d5e6bd -- tools/slowstart_early.sh`). Default behaviour unchanged (SLOWSTART_EARLY unset).
- Data: (scratch data, not published) (raw .iq removed by the batch).
- Re-run: `tools/slowstart_switch_batch.sh (scratch data, not published) 30`.

Reused/Adapted/New: Reused tools/slowstart_switch_batch.sh, slowstart_guard_v23.sh, swap_daemon.sh hook unchanged (no edit needed: the guard passes the early line through). Adapted tools/slowstart_early.sh (circ trigger, circ logging for targets). New: nothing.
Files made: tools/slowstart_early.sh (edited, commit 1af63be) - circ >= 0.14 trigger - kept | notes/research/slowstart-switch-1209.md (this section) - kept | (scratch data, not published) - raw batch data - kept

## v2.3 made default (12-09)
Context: our own Goggles 3 analog receive add-on; decision 12:39 to make the early check + antenna switch the default. Nothing leaves the PC/goggles.
- Install path (same one the batch used, only the env var moved into the conf): `tools/swap_daemon.sh` picks `slowstart_guard_v23.sh` when SLOWSTART_EARLY is log/redo/switch. New: `EARLY=switch` line in `tools/slowstart.conf`, and swap_daemon.sh reads it when the env var is unset (inside the guard branch only, so status/DRYRUN/fake-ODJI tests are unchanged). Row `v2.3` added to `tools/standards.tsv`; pinned copies in `bin/standards/v2.3/` (hook, conf, guard_v23, early.sh). Backups: `tools/swap_daemon.sh.bak-20261209-1240`, `slowstart.conf.bak-...`, `standards.tsv.bak-...`.
- Note: the batches ran in MODE=log (no redo). v2.3 runs MODE=redo + switch: if no antenna passes, normal early redo (never seen live; the 3-start test did not hit it).
- md5: guard_v23 1b945529482128c6628827d7841819b2, conf 559c0ee3ab1af89f1ff7efc0fb22ca32, early.sh 437043f72a791b6db9179b445489cc1d, hook/daemon unchanged. Pinned v2.2 guard 3b3a7354..., v2.2 conf a82c144d... untouched in bin/standards/v2.2/.
- 3 plain starts (scratch (scratch data, not published)): all marker v2.3, `ver=v2.3`, `early=` present, rc=0, 26 s each. #1 early OK lock 97.8 %; #2 g2=1.152 circ2=0.144 -> SWITCH to ANT3 (g3=0.991), lock 98.4 %, sig -51 dB, mask 0x08 applied; #3 early OK lock 97.2 %.
- Undo proven live: `cp bin/standards/v2.2/slowstart.conf tools/slowstart.conf && tools/swap_daemon.sh v2.2` -> marker v2.2 (that run hit a real slow start, antsweep a0=92 %, redo, attempt 2 lock 99.2 %). Then back to v2.3 (early OK lock 97.9 %); goggles now on v2.3.
Reused/Adapted/New: Reused guard_v23, early.sh, the batch's env path. Adapted swap_daemon.sh (conf default), slowstart.conf (EARLY line). New: bin/standards/v2.3/, standards.tsv v2.3 row.
Files made: bin/standards/v2.3/* - pinned v2.3 copies - kept | STANDARDS.md v2.3 entry - kept
