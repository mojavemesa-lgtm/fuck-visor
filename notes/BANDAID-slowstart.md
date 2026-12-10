# BANDAID: slow start detector + automatic redo (2026-12-09)

This is a BANDAID. It hides a fault whose cause is not known. Its main job is the RECORD: when a real fix exists, the record goes quiet.

## Symptom
About 1 in 3 full radio start-ups (55 of 179 counted starts, notes/research/slowstart-pattern-oldresults-1209.md) (bring-up + daemon) comes up "slow": raw I/Q is bad (I/Q gain mismatch, circularity), the radio locks on only
~10-30 % of frames (~7 locked frames/s instead of ~33) and the picture is poor. It stays that way until the next full start-up. A repeat start-up usually fixes it.

## What is known about the cause (not fixed, not found)
- Not our test transmitter and not our code: slow starts also happen with the transmitter OFF during start-up (5 of 14) - notes/research/slowstart-tests-txoff-memwindow-1209.md.
- Older than all our timing changes (notes/bimodal-1208.md); the host-side sequence is deterministic - (private working note, not published) (also codehunt-2/3/4*-1209.md).
- Every slow start shows the I/Q mismatch fingerprint (g 1.08-1.77, circ 0.21-0.52, correlation ~0); a few good starts show it with correlation +0.2..+0.4 ("odd" starts) - notes/research/slowstart-testA-readback-1209.md and the txoff report. Tools: tools/txoff_fp.py, testA_an.py, iqscore.py.
- So the dice are rolled inside the goggles' own start-up (stock agent / radio hardware).

## What the bandaid does
tools/swap_daemon.sh (every normal start: v1, v2, test builds) hands over to tools/slowstart_guard.sh, which runs the normal start-up, then:
1. Waits 3 s, then measures in 5 s windows from the daemon's own analog.status: lock share = delta demod_radio_locked / delta demod_radio_frames, plus signal_db.
2. No transmitter (signal_db <= -55; tx on = -38, tx off = -65) -> "no signal, unjudged", no redo. Frames/s < 5 -> NOFRAMES, unjudged.
3. First window >= 85 % locked = GOOD. Two windows in a row <= 60 % = SLOW (sure). Anything else after 4 windows (~20 s) = UNSURE (logged, no redo).
4. SLOW and MODE=redo: log it, redo the full start-up (the same swap_daemon.sh path as a manual restart). At most 3 redos in a row (`GUARD:` in the code);
   then a loud "GAVE UP" line and the picture stays as it is.
5. Every start-up attempt writes ONE line, good ones too.
The 85/60 limits are the labels used in the 12-09 tests; the offline fingerprint was used to cross-check them (notes/research/slowstart-bandaid-1209.md).

## Switches
- Default: redo. Detect-and-log-only: `SLOWSTART=log tools/swap_daemon.sh` for one start, or set `MODE=log` in tools/slowstart.conf for good.
- Off completely: `SLOWSTART=off` or `MODE=off` (plain old swap_daemon.sh).
- Test only: SLOWSTART_FORCE_SLOW=N pretends the first N attempts were slow (the line carries `inj=1`, left out of the rate).

## The log
On the goggles: /data/local/tmp/slowstart.log (append-only, /data survives reboots). Pull and summarise on the PC: `tools/slowstart_pull.sh` (add `--all` to list slow / unsure / odd lines).
The copy goes to logs/slowstart-goggles.log. Summary line: starts, good, slow_detections, redos, give-ups, unsure, no-signal, rate.
Line fields: ts, boot (goggles boot id, first 8), run (one run = the first start and its redos), attempt (1 = first, 2.. = redos), ver (v1/v2/none), mode,
verdict (GOOD SLOW UNSURE NOSIGNAL NOFRAMES NODATA STARTFAIL), action (none redo logonly GAVEUP), lock (% per window), locked_s, frames_s, sig_db, amp_e4, noise_e4, windows, soc_t0_c, soc_t4_c.
Temperature (added 2026-12-09, in EVERY line, read at the moment the start is judged, degrees C, 1 decimal): the goggles have no /sys/class/thermal zones, so the two SoC on-chip monitor points
/sys/devices/platform/soc/f8100000.apb/f8046000.omc/temp0 (soc_t0_c, hottest, ~50 C idle) and temp4 (soc_t4_c, coolest, ~46 C idle; sensor gives milli-degrees, divided by 1000). `-` = unreadable.
Old lines have no temperature field and stay readable (blank, skipped in the temperature table). Slow rate per temperature: `tools/slowstart_pull.sh --temp` (or `python3 tools/slowstart_summary.py --temp [--bin 2] [--field soc_t4_c] LOG`).
(Also seen, not logged: /sys/kernel/pmic/temp0 reads a constant 80, so it is not a live temperature. No radio-chip sensor is exposed.)
Lines from tools/slowstart_fptest.sh also carry `judgeonly=1` and the I/Q fingerprint (fpA_*, fpB_*).
Odd starts to study: verdict=GOOD with windows>1 (late lock), UNSURE, lock between 60 and 85.

## "Fixed" means
Slow detections = 0 over 50 or more starts with the redo switched off (MODE=log), with signal present on every judged start (check the no-signal count).
Then remove the redo; keep the log.


## 2026-12-09 12:40 v2.3 = DEFAULT: early check + antenna SWITCH (still a BANDAID, cause unknown)
Decision 12-09 12:39: EARLY=switch in tools/slowstart.conf, standard v2.3 (STANDARDS.md). Early ANT2 dump at +0.5 s; slow if g or 1/g > 1.12 OR circ >= 0.14 -> run on a clean ANT3, else ANT0, else normal redo. 50 starts: 12 slow, 11 caught live, 0 false switches, 0 misses with the circ rule. Cost: ANT3 is ~13 dB weaker; thresholds tuned on a close TX only. Cause still unknown (the ANT2 chain sometimes comes up sick); proper fix = find why. KEEP WATCHING the `early=` fields in /data/local/tmp/slowstart.log (`tools/slowstart_pull.sh --all`): switches that are not slow, slow starts with early=OK (misses), early=ERR. Undo: `cp bin/standards/v2.2/slowstart.conf tools/slowstart.conf && tools/swap_daemon.sh v2.2`. Trail: notes/antpick-smart-picker.md, notes/research/slowstart-switch-1209.md.

## 2026-12-09 evening v2.4 = standard (live from 22:53): smart antenna picker on the goggles (still a BANDAID, cause unknown)
What changed: the early check keeps working as in v2.3 but ANT0 now has its own limit (G0MAX=1.20; the v2.3 limit 1.12 would have refused a healthy ANT0 in 5 of 8 starts). The probe also showed one slow start the early check missed (ANT2 g 1.094, circ 0.092, both under the limit). So after the late judge the guard starts `tools/antpicker_g.sh` on the goggles (PICKER=on|watch|off in tools/slowstart.conf): when the lock stays low it scans all four antennas once and switches to a clean one; healthy pictures cost nothing. Log: /data/local/tmp/picker.log. Files: tools/slowstart_guard_v24.sh, tools/slowstart_early_v24.sh, tools/antpicker_g.sh; pinned copies bin/standards/v2.4/. Details and live result: notes/research/v2.4-install-1209.md. Undo: `cp bin/standards/v2.3/slowstart.conf tools/slowstart.conf && tools/swap_daemon.sh v2.3`.
