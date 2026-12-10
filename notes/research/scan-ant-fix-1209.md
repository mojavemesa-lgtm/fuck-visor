# scan-ant fix (hook cmd 20, -DM7_SCANANT) - 2026-12-09

Context: our own Goggles 3 as analog FPV receiver, receive only. scan-ant only reads I/Q the radio already captures; nothing leaves the PC/goggles.

## Cause (PROVEN)
Every reply was 0xe0000005 because the capture buffer WRAPPED and the check treated a wrapped capture as "no data".
- run_iq_capture_once() with sf_count 2 (2 ms of I/Q, ~490 KB at 8 B per chain pair) is longer than the scan buffer (cap_len 0x28000 = 160 KB). The engine wraps; the function reports the pointer as `st | 1` (bit 0 = wrapped).
- Old check (hook_m7pick_cs.c ~1985): `if (!(st > IQ_DUMP_DST && (st & 1u) == 0u)) status = 0xe0000005` -> a wrapped pointer always failed.
- AnalG3N's CMD_SCAN_CH (18442b1, MIT) has `valid = (st > DST && (st&1)==0) ? (st-DST)&~7 : cap_len;` so in every "not a clean mid-buffer pointer" case he takes the WHOLE buffer, which after a wrap is full of fresh data. Our port dropped this fallback (the "stale-buffer fallback" the port report suspected: it is not stale, it is the wrapped, full buffer). Our own CMD_SCAN_CH (hook ~1909) still has it.
- Evidence after the fix: the reply's write pointers are st=0x731dae09,0x731dd541 (and 0x731ec001,0x731d8001 etc.) - bit 0 set on both captures in all 120 replies; nsamp = 8192 on both pairs. (The old daemon line did not print st, so the pre-fix st value was never seen directly; the hook-side time of ~12 ms for two captures, not 2x40 ms timeout, already showed the captures did finish.)
- Not the cause: write pointer never starting, timing/timeout, cs ring owning the buffer (the ring re-arms by its identity check after the scan, video lock was unaffected).

## Fix (-DM7_SCANANT build only)
hook_m7pick_cs.c, case CMD_ANT_SCAN: failure only when `(st & ~1) < IQ_DUMP_DST` (pointer never reached the buffer = capture did not start). Wrapped (bit 0) -> valid = whole cap_len; clean -> (st - DST). Daemon (-DDAEMON_SCANANT) now also prints `st=<ptr0x0c>,<ptr0x03>` in the scanant line (diagnostic; scan_ant.sh parser unaffected).
Pins checked after rebuild: default hook md5 d102a89840536cebcaad0af255c4b418 (bin/s2_ap_hook_g3.m7pick-cs.bin, build script aborts if it changes), default daemon a0081f31d13dfa77de2f73efa5a771c2. Scan hook = 20864 B (limit 24576).
Backups: sim/hook_m7pick_cs/hook_m7pick_cs.c.bak-20261209scanfix, sim/s2_sdr_daemon_fix35.c.bak-20261209scanfix, bin/*.bak-20261209scanfix, tools/scan_ch_test.sh.bak-20261209scanfix. Revert: `git checkout -- <path>` (or git revert of the commit).
Attempts: 1 (worked first time, stop rule not reached).

## Live results (goggles over adb, test TX via txoff_esp.py, tools/scan_ch_test.sh, 3 starts, 40 scans each, 120/120 status 0x00000000)
Typical scan (rms = x100 scale divided out; cm; g = I.std/Q.std):
| ANT | rms | cm | g | note |
| ANT0 | ~1800 | ~1315 | 1.12-1.19 | steady |
| ANT1 | 1430-1860 | 1145-1350 | 1.06-2.9 | the only unsteady chain: rms dips and g jumps up in many scans |
| ANT2 (default) | ~1830 | ~1331 | 1.000-1.03 | cleanest g, steady |
| ANT3 | ~440-450 | ~1255 | 0.99-1.02 | rms 4x lower than the others, g about 1.00 |
Sanity: ANT2 and ANT3 both have g ~1.00 (balanced I/Q = clean chains); ANT3 reading ~4x lower rms is the known level difference seen in earlier work (notes/research/antpick-cm-offline-1209.md: "ANT3 is always about 4x lower even when clean"), so rms alone cannot rank ANT2 vs ANT3; g (and cm) can. ANT1 looks disturbed (g up to 2.9) - not investigated. Raw: (scratch data, not published),r2,r3 (scan_vals.txt, scan_raw.txt).

Lock % (locked windows / windows, per start, 40 s baseline then 40 s scanning once per iteration ~1.2 s):
| start | no scan | with scan |
| r1 | 98.0 | 99.1 |
| r2 | 96.7 | 98.7 |
| r3 | 97.1 | 98.7 |
Lock % is not hurt. BUT windows/s (picture rate) is: with a scan every ~1.2 s the rate falls from ~35 to ~19-20 windows/s (same in 3 starts; first runs showed it, first-run numbers there were per-iteration and were corrected in tools/scan_ch_test.sh to per-second using PC timestamps). Isolation run (goggles-side loop, no adb per scan; scratch/scanfix/cost/d2): none 32.9 f/s, one scan per 4 s 32.9 f/s (no loss), one scan per 1 s 19.2 f/s, none after 33.9 f/s. A single scan costs roughly 10-15 windows (~0.3-0.4 s of video, mostly daemon quiesce/ring re-arm; the hook part is ~15-18 ms). A plain r32 peek once per ~0.9 s costs only ~3 f/s, so the loss is from the capture re-arm, not from the queue. => Use scan-ant at most every ~4 s or more (no visible loss at 4 s). Cause of the per-scan re-arm cost is not investigated (guess: cs ring re-arm + settle after the capture engine was re-programmed).

## End state
Goggles back on standard v2.3: `tools/swap_daemon.sh status` = marker v2.3, daemon md5 a0081f31d13dfa77de2f73efa5a771c2, pinned hook md5 d102a898... in bin. One start's lock after the last restore: 96.2 % (SLOWSTART line, verdict GOOD, early=OK); a following 35 s window 97.1 %. TX left as started by txoff_esp.py (running).

## NEXT STEPS
1. Picker on top of scan-ant: rank by g (closest to 1.00 and low), cm as tie-break; rms only within the same pair of chains (ANT3 reads 4x lower). Needs a trial with an ANT2 slow start (g in the slow vs clean case) - not tested here (all 3 starts were clean).
2. Look at ANT1's unsteady g (interference, or chain fault?).
3. Reduce per-scan cost (re-arm) if scans more often than every ~4 s are wanted; or shorten cap_len (0x28000 wraps at 2 ms anyway; a smaller sf_count would shorten the capture).

Reused/Adapted/New:
- Reused: AnalG3N's "whole buffer when the pointer is not a clean one" rule (MIT, 18442b1); our run_iq_capture_once, tools/scan_ch_test.sh, tools/swap_daemon.sh, build scripts with the md5 pin check.
- Adapted: scan check in CMD_ANT_SCAN (wrap = valid); scan_ch_test.sh rates per real second.
- New: st= field in the daemon scanant line; scratch cost.sh/dip2.sh isolation scripts.

Files made:
- sim/hook_m7pick_cs/hook_m7pick_cs.c - wrap fix in CMD_ANT_SCAN - kept (proven live)
- sim/s2_sdr_daemon_fix35.c - st= in scanant line - kept (proven live)
- bin/s2_ap_hook_g3.m7pick-csscan.bin, bin/s2_sdr_daemon.fix35scan - rebuilt test pair - kept (proven live, 120 ok scans)
- tools/scan_ch_test.sh - per-second rates - kept (run 2x)
- (scratch data, not published) (r1-r3 runs, cost/cost.sh, dip.sh, dip2.sh) - scratch - cost.sh: kept but its scan_4s phase was dominated by adb overhead (19 f/s, misleading), dip2.sh is the clean test
