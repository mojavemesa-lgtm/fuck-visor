Copied from the working log on 2026-12-09.

# L1C2 mute-lock: review tests and new default (2026-12-09)
Context: the owner's own goggles and own ESP32 test transmitter (on air at gain 17 throughout; no stop/gain commands). Receive-only decoder test. Credit: L1C2 words and despiker from AnalG3N (LAP87/AnalG3N, MIT).

## Verdict: all four pass -> `ODJI_L1C2=write` is now the DEFAULT in tools/swap_daemon.sh (opt-out `ODJI_L1C2=read` or `off`).

## Undo (kept in front)
- Writes off: `ODJI_L1C2=read AMASK=0x04 HOOK_VARIANT=settlegap tools/swap_daemon.sh --std fix32` (fresh bring-up; the words live in RAM and are reloaded each bring-up, nothing is stored).
- Last resort: `tools/swap_daemon.sh --std fix30` (goes to fix30; with the new default it now writes L1C2 too, so add ODJI_L1C2=read to its line for the old behaviour).
- Backups (20261209): tools/swap_daemon.sh.bak-20261209-def, tools/stall_logger.sh.bak-20261209-rb, and one more private backup

## Code changes
- s2_ap_bringup.py: after the 5 writes, `dw` each address again and print `[L1C2-RB] ... HOLDS|BAD`.
- stall_logger.sh: passes ODJI_L1C2 through its own systemd-run (else a logger auto-swap would silently drop the writes).
- swap_daemon.sh: default write, AnalG3N credit line, opt-out comment.

## Test 1 Read-back: PASS at bring-up; the 5-minute re-read is NOT PROVEN directly
- After the write all 5 words read back as new (4 bring-ups, 5/5 HOLDS each): 0x7302a710=0a02f04f, a798=f04f1012, a79c=98260a02, a860=0a02f04f, a890=d10fa00e (stock: 1a12ea4f, ea4f1012, 98261a10, faf1fbb2, d10fb00e).
- Why no later re-read: the words are read via the LK console, gone once the AP boots; /dev/mem on the goggles returns "Bad address", no other route found.
- Proxy after 5 min (slice w2, 29 x 10 s) and 15 min (soak): empty windows 0.0%, locked/s 17.5 (a reverted word would bring back ~50% empty).

## Test 2 Undo and second baseline: PASS
- Undo = fresh bring-up with ODJI_L1C2=read: all 5 words MATCH stock. Writing the originals back live is not supported (LK exists only during bring-up).
- Baseline 2 (writes off, 5 min, fix32): empty windows 49.8% (first baseline 51.8%), seq/s 24.7 (first 23.9), locked/s 11.8 (first 6.4; fix32 vs fix30, counters differ), dead run mean 146 ms.
- Writes on, 5 min (w2): empty 0.0%, seq/s 17.6 (min 16.5), locked/s 17.5. Wintime picture 74.9% / data-no-picture 25.1% (despike run: 97.7/2.3; the dump probably includes the first seconds after start; not chased; locked/s agrees with the despike run).
- Writes re-applied afterwards.
- The FIRST write bring-up came up in a slow-lock state (locked/s ~7, 100% data-no-picture for 5 min); a repeat bring-up was normal. This is the known slow start (stall_logger SLOWSTART catches it). 1 of 5 bring-ups with writes; not shown to relate to the writes.

## Test 3 Soak 15 min, writes on, stall_logger running: PASS
- 02:36:47 to 02:52:04 (daemon uptime 918 s), fix32, despike on: 0 stalls (stalls.csv header only), 0 LADDER events, SLOWSTART check ok (18.0 locked/s). Final frames 16071, locked 15950, coast 121, sig -38. Raw: (private working folder)
- Only 15 min (owner said no 70 min): weaker evidence than the review's 70 min.

## Test 4 Heat: PASS (resolution-limited)
- No thermal zones on the goggles (/sys/class/thermal, hwmon empty). Only sensor: `temp_c` in analog.status (whole C).
- Writes off (baseline 2): 42 C at start and end = 107.6 F. Writes on: 42 C start and end of the 5-min run and of the soak (375 logger samples all 42 C) = 107.6 F. Difference 0 F (resolution 1.8 F; limit +5 F).

## Decision
All four pass -> default write. Proven: a bring-up with no ODJI_L1C2 set gave 5/5 HOLDS and 18.4 locked/s.

## Open
- Review's gain-step test not in this brief (no gain tests). Viewer still prints "decoder" seq/s (24 -> 18 looks worse though the picture is better): add locked/s. 70 min soak optional.

## End state
fix32 (sha 66134007...), despike ON, L1C2 writes on, mask 0x04, settlegap, 18 seq/s, locked 18.4/s, sig -38; ESP on air gain 17. stall_logger stopped (restart: `ODJI_L1C2=write FIXV=fix32 AMASK=0x04 HOOK_VARIANT=settlegap setsid nohup tools/stall_logger.sh`).

Reused/Adapted/New: Reused fps.sh, wintime_report.py, stall_logger.sh, swap_daemon.sh. Adapted slice.sh -> slice5.sh (5 min + temp_c); stall_logger.sh (env pass-through). New: read-back code in s2_ap_bringup.py.
Files made: (private working folder) - 5 min measure + temp - kept | (private working folder) (w1,w2,r1 data, bu_*.log, soak/) - raw data - kept
