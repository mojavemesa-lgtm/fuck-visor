Copied from the working log on 2026-12-09.

# Clean ANT2 vs ANT3, one bring-up (check A of ant3-review-1208.md (private working log)), 2026-12-08 07:00

Run: research/ant3/clean/clean_run.sh (private working log) (fresh `swap_daemon.sh --std fix19`, sleep 20, set-antenna 1 2 1 2 at 15 s, dump-wintime, pull).
Data: research/ant3/clean/wt_clean1.csv (private working log) (2082 windows, 98 s). Analysis: antog5.py + review/premiss.py unchanged, outputs in clean/antog5_out.txt, premiss_out.txt.
Mapping (research/dead-third-antenna-hop.md (private working log):12): set-antenna 1 = mask 0x04 = ANT2 (standard), set-antenna 2 = mask 0x08 = ANT3.

## Caveat on segment timing (method)
set-antenna does not write an "amask applied" peek line, and the phone clock and wintime mono clock are not linked. Segment edges were
anchored from the stall logger's rate.log (ant= field switched 07:00:58, 07:01:13, 07:01:28, matched to wintime start ~07:00:10) = wt 20 / 48.5 / 63.5 / 78.5 s
(clean/peek_amask_sh0.txt is the synthetic file fed to the scripts). Edge error about +-2 s; shifting edges -2/+2 s changed nothing material (below).
The first set-antenna 1 is a no-op (already ANT2), so the first ANT2 segment is the long one; antog5 keeps its last 12 s. First 20 s dropped.
The radio STALLED at ~95 s of the run (07:01:46, logger bandaid re-swapped to fix19 afterwards); rows after ~94 s ignored (last segment ends 78.5+; unaffected).
Only 2 segments per antenna, ~11 s each (22 s per antenna), so counts are modest.

## Per antenna (shift 0)
| | ANT2 (std) | ANT3 |
|---|---|---|
| windows/s | 22.6 (23.4, 21.6) | 21.2 (22.5, 20.0) |
| picture % per segment | 37, 36 | 24, 30 |
| picture windows/s | 8.24 | 5.73 |
| empty % overall | 50 | 49 |
| empty % in 0xec gain phase (57% of windows) | 86 | 85 |
| empty % in live phases 0x0a / 0x2b | 1 / 1 | 0 / 1 |
| weak % in 0x0a phase / picture % in 0x0a | 36 / 63 | 65 / 35 |
| picture % in 0x2b phase | 90 | 74 |
| pre (premiss.py) | 100% | 100% |
Shift -2 s: ANT2 8.12 pic/s vs ANT3 5.80. Shift +2 s: 7.73 vs 6.08. (Never reversed.)

## Verdict
ANT2 (standard) is better: ~8.2 vs ~5.7 picture windows/s (about 30-45% more; picture 36% vs 27% of all windows). Cause is in the live gain phases
(0x0a: weak 36% vs 65%; 0x2b: picture 90% vs 74%); the 0xec phase is ~85% empty on both, so identical. windows/s equal within 1/s. pre is 100% for both, so the
presend bug does not bias this comparison.
Noise: the two segments of one antenna differ by 0.9 (ANT2: 8.68/7.75) and 0.7 (ANT3: 5.35/6.09) pic/s; the gap (2.5) is ~3x that. But it is ONE run, 2 short segments
each, alternating 2,3,2,3 with ANT2 first. Run-to-run noise between bring-ups is unmeasured. Earlier TRIED.md:28 said both are equal in 0xec: confirmed for 0xec only.

Final state: goggles on fix19 standard (set-antenna 1); the stall logger re-swapped after the stall; confirmed 07:03 via analog.cmd tail and rate.log ant=1.
