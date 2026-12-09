# What predicts a slow start? Offline analysis of existing results (2026-12-09)

Context: our own Goggles 3, receive-only analog video add-on. This is a desk analysis of logs and captures that already exist. Nothing was run on the goggles, adb or the ESP32.
Scripts and data table: (scratch data, not published) (data.py = the ordered outcomes, an.py = all the statistics). Not committed.

## Short answer
- Nothing in the existing data predicts a slow start. Position in the session, time since the session began, the previous start's outcome, the transmitter state, the start-up path and the clock time all show no significant effect. The data cannot rule out small effects.
- The big swings between sessions (14 % to 40 %) are what chance gives for sessions of 14-45 starts around one common rate of about 31 %. Chi-square of the 8 ordered session rates vs the pooled rate = 4.6 on 7 degrees of freedom (5 % critical value 14.1): no excess spread. The only real difference between sessions is the depth of a slow start (below).
- Heat: no usable reading exists (see "Heat").
- Cheapest next observation: see the end.

## Sources and how well I read them
- Read in full: notes/research/slowstart-tests-txoff-memwindow-1209.md, slowstart-bandaid-1209.md, slowstart-testA-readback-1209.md, codehunt-4-history-1209.md, notes/slow-state.md, logs/slowstart-goggles.log (parsed in full, all 47 lines), the 45 diag1/diag1b label files and 45 bring-up logs (numbers extracted), the txoff labels (21) and testA labels (14), slowroot summary.txt and cap_c2.log.
- Skimmed (heads or greps only): notes/bimodal-1208.md, research/goodbad-start-1208.md, slow-bringup-rootcause-1210.md, notes/stall_log/ (only grepped for temperature), LOGGER_V2.md.
- Not read (not needed for this question): codehunt-1/2/3/4b/4c bodies, slow-bringup-diag-step*, method-review, analg3n-slowstart, the I/Q files themselves.
- Searches run: `recall "slow start bring-up results"`; grep for temp/thermal in research/, notes/, tools/ and the scratch dirs slowdiag1, slowdiag1b, slowdiag2, slowroot, slowstart*, testA, codehunt3, methreview. Folders listed in the brief were read as stated; the 10tb disk was not touched.

## Per-session start list (ordered, one row per session)
Slow = the label used by that session (lock share below 60 %, or the raw I/Q fingerprint for test A). Times are the label times (12-09) or file times (12-08 sets, which are only good to a minute or two).
| session (clock) | starts | slow | rate | slow in first half / second half | median gap between starts | notes |
|---|---|---|---|---|---|---|
| 12-08 bimodal s1-s6,d1-d4,r1-r4 (08:01-08:25) | 14 | 5 | 0.36 | 3/7, 2/7 | 83 s | the 7 further starts of the 9/21 set (fixed04, fixed04b, fixed04c, auto2, auto, auto3, auto_nc1) have no order or time: they only count in the totals (4 more slow, 3 good: 9/21) |
| 12-08 goodbad (08:31-09:31) | 18 | 7 | 0.39 | 3/9, 4/9 | 120 s (60 s to 17 min) | different add-on build per run; this is the "7/18" |
| 12-09 rootcause (05:23-05:42) | 22 | 5 | 0.23 | 1/11, 4/11 | 42 s | the report says 5/20; I count 22 (a1-a6, c1, c2_1-12, h1, final1, final2); same 5 slow |
| 12-09 diag1+diag1b (08:20-08:53, one continuous session) | 45 | 13 | 0.29 | 6/22, 7/23 | 44 s | = the "8/30 + 5/15" |
| 12-09 txoff test (09:25-09:46) | 21 | 7 | 0.33 | 3/10, 4/11 | 57 s | 14 transmitter-off starts: 5 slow; 7 on: 2 slow. Slow at start numbers 3, 6, 7, 13, 17, 19, 20. Per batch of 7: 3, 1, 3 |
| 12-09 test A, old add-on (09:52-10:01) | 14 | 2 | 0.14 | 1/7, 1/7 | 39 s | label = raw I/Q fingerprint, one dump per phase |
| 12-09 fp1 fingerprint harness (10:10-10:17) | 15 | 4 | 0.27 | 2/7, 2/8 | 29 s | from the guard log lines 2-16 |
| 12-09 e2e v2 path through swap_daemon.sh (10:17-10:31) | 30 | 12 | 0.40 | 4/15, 8/15 | 24 s | real outcomes only (the 6 forced-slow test lines count by their real result; the no-signal line is dropped); this is the "12/30" |
| Total with order (8 sessions) | 179 | 55 | 0.31 | 23/88, 32/91 | | plus 7 unordered 12-08 starts (4 slow) |
Note on the brief: the tester's list "9/21, 7/18, 5/20, 8/30, 5/15, 5/14 off, 2/7 on, 2/14, 12/30" matches my table. The "slow rates varied a lot" statement holds only for the raw numbers, not statistically.

## Tests, one candidate at a time (small samples; "not enough data" where it applies)
1. Position in the session (start number / minutes since the session began).
   - Pooled first half 23/88 (26 %) vs second half 32/91 (35 %): Fisher p = 0.20. Within-session shuffle test of "slow starts sit late": pooled P = 0.23. Single sessions: no one reaches 0.05 (rootcause 0.08 late, goodbad 0.07 late, bimodal 0.07 early, e2e 0.15 late); with eight sessions tested a couple of 0.07-0.08 is what chance gives, and they point in both directions.
   - No session shows a steady rise. The longest clean run, diag1+1b (45 starts, 33 min): slow share by blocks of 15 = 4, 4, 5 of 15.
   - Verdict: no effect seen; a mild late tilt (26 % -> 35 %) cannot be excluded at this n.
2. Gap since the previous start, and how long the goggles had been on.
   - Inside sessions the gap is almost constant (24-120 s), so it cannot be tested there. The goggles' on-time was not logged anywhere (the daemon's uptime_s restarts every bring-up; the guard log boot id is the same for all 47 lines, i.e. one boot, no duration). The USB device number in the bring-up logs counts re-enumerations since the last USB reset: it is just the start number again.
   - First start of a session (the only start after a long gap, 10 min to hours): 2 slow of 8, vs 53 of 171 for all others (31 %). Not enough data (8 first starts).
   - Verdict: not testable with this data.
3. Time of day. All data lie between 05:23 and 10:31 (12-09) and 07:00-09:31 (12-08). Session rates 14-40 % show no order with clock time (05:23 23 %, 08:20 29 %, 09:25 33 %, 09:52 14 %, 10:10 27 %, 10:17 40 %). The sessions are far too few and too close in time to see a time-of-day effect. Not enough data.
4. Previous start's outcome (do slow starts come in runs?).
   - Pairs inside a session only (171 pairs): after a slow start 16/55 slow (29 %); after a good start 37/116 slow (32 %); Fisher p = 0.86. Count of slow-slow adjacent pairs 16, chance (shuffle within each session) gives >= 16 in 49 % of shuffles.
   - Same without e2e: 11/43 (26 %) vs 30/99 (30 %), p = 0.69. e2e alone: 5/12 vs 7/17 (42 % vs 41 %), p = 1.0. 12-09 clean sessions only: 6/31 (19 %) vs 24/81 (30 %), p = 0.34 (if anything fewer runs than chance).
   - The "bunches" in the newest run: one real string of 4 slow starts in a row (10:26-10:27) plus shorter ones; of the two GAVE UP lines in the guard log, one was a forced test chain whose real results were good. By simulation at a 40 % rate, P(a run of 4 or more somewhere in 30 starts) = 0.37, and P(two separate such runs) = 0.06. Runs count in e2e: 15 vs 15.4 expected for 12 slow of 30.
   - Verdict: slow starts look independent from start to start. Not enough data to rule out a weak dependence.
5. Start-up path, add-on version, waits/trim, antenna.
   - Rate by path: txoff-style harness (diag1, diag1b, txoff, fp1, rootcause, same add-on family) 29/103 = 28 %; test A, the 12-07 4.3 KB add-on with the old timings, no trim, no L1C2: 2/14 = 14 % (Fisher vs harness p = 0.35); e2e v2 path 12/30 = 40 % (p = 0.26 vs harness); 12-08 sets 12/32 = 38 %. No difference is significant. All 14 + 103 + 30 + 32 together show the slow state in every configuration, as codehunt-4 says. Trim, antenna and wait changes were not run as separate series, so their effect on the rate is not testable from this data (codehunt-4 says the same).
   - Transmitter on/off (txoff test): 5/14 off vs 2/7 on, Fisher p = 1.0. In the transmitter-off session the 5 slow starts were at start numbers 3, 6, 7, 19, 20 of 21 (together with the 2 slow on-starts 13, 17).
   - The one real difference between paths is DEPTH: the v2 swap path (e2e) gives lock 1.5-6 % (0.4-2 locked/s) in all 12 slow starts, while every other session gives 8-42 % (about 6-9 locked/s). Frames per second were normal in both. Same daemon (fix35, v2) in txoff, fp1 and e2e, so the daemon is not the difference; e2e is the only series using the plain swap_daemon.sh start with the cs add-on and no raw I/Q dump or `bw 4` / `tune` before the daemon starts. Why it is deeper there is unknown (could be the add-on variant, or the missing pre-daemon radio commands). It does not change how often slow starts happen (40 % vs 28 %, p = 0.26).
6. Cheap signs BEFORE the outcome is known.
   - Bring-up logs of all 45 diag starts (extracted: tick counts before and after the agent start, time of the 37 boot-loader commands, USB device number, "stock modem not finished" warning): no separation. Pre-agent ping tick 1611 or 1612, post-agent tick 5179-5203 in both groups; LK command time 1.04-1.38 s both. Matches goodbad-start-1208 item 6 ("bring-up logs identical except tick counts, no separation").
   - Signal level, burst amp, noise: random both ways (goodbad-start-1208 item 5, skimmed).
   - Only real pre-outcome sign found: the raw I/Q fingerprint (I/Q gain ratio g > 1.07 with correlation about 0) measured at +0.5 to +3 s, before the daemon starts. In the txoff test it matches the lock label in 7 of 7 slow starts, and in 11 of 14 good ones it is clean (3 good ones look odd or positive-correlated). It is taken after the bring-up has finished, so it is an earlier read-out of the same state, not an independent cause. With the transmitter off the fingerprint at +0.5 s shows nothing (no signal to mirror), so there it only appears once the transmitter comes on.
   - Verdict: no pre-start predictor in the logs.

## Heat
- A temperature field exists: analog.status `temp_c`, logged by stall_logger (rate.log "temp=", stalls.csv) and in the slowroot state dumps. Every value I found is 42: 6,446 rate.log samples, 103 stalls.csv rows, 258 temp_c= lines in notes/research, 7 slowroot state files, 20 bimodal status files. A reading that never moves while the goggles run for hours is a stuck or fake value and carries no information.
- Other thermal sources: LOGGER_V2.md and stall_logger.sh state that /sys/class/thermal and hwmon are empty on this goggles. None of the diag1/diag1b/txoff/testA/fp1/e2e captures contain a temperature.
- So: NO usable temperature or thermal reading was logged anywhere. Heat cannot be confirmed or excluded from logged data. What the data does say, as a proxy only: no session shows a rise of slow rate with time (see item 1), and the tester's transmitter-off session (below) did not.

## The tester's reasoning, tested
Claim: "if heat were the cause, the transmitter-off session (also many restarts in a row) should have shown it too."
- That session: 21 starts in 20 minutes (09:25-09:46), 7 slow, at start numbers 3, 6, 7, 13, 17, 19, 20. Early half (1-10) 3 slow, late half (11-21) 4 slow, Fisher p = 1.0. The 14 transmitter-off starts alone: the first 7 OFF starts have 3 slow (start numbers 3, 6, 7), the last 7 have 2 slow (19, 20). It has slow starts early (start 3, at minute 2), so a slow start does not need a warm-up. There is a late cluster (19, 20 after 17) but also a cluster at 6-7; this is no rise over time.
- Other sessions: rootcause 1/11 early vs 4/11 late (the strongest "rise"), goodbad 3/9 vs 4/9, e2e 4/15 vs 8/15 (p = 0.26), bimodal 3/7 vs 2/7, diag 6/22 vs 7/23. Only 3 of 8 sessions have more slow starts late; every first half already contains slow starts, including the first start of two sessions (bimodal s1, diag1 start 1).
- Verdict: the reasoning is sound but weak. The transmitter-off session had many restarts in a row and showed slow starts from start 3 on and no rise, which fits "not a heat-up effect" in the sense of heating by running the goggles. It cannot test other heat routes (heat from the radio chip at start-up itself, or heat from the PC side), because no temperature was measured and the sensor value is frozen. It also cannot rule out that the transmitter-off starts are a cooler load (transmitter off, no strong signal), though the ON controls (2/7) were not different. The sample sizes (7 slow in 21) cannot show a modest rise; a rise from about 20 % to about 45 % may well be missed at these sizes (not computed).
- One more caution for the tester's argument: a heat model would not be expected to give independent, session-flat rates like these; the data do fit "a fixed chance per bring-up, about 31 %, no memory". That is the simplest reading, and it does not need heat, position or history.

## Slow-start rate, on one number
Pooled 55/179 = 31 % (95 % interval about 24-37 %); with the 7 unordered 12-08 starts 59/186 = 32 %. "About 1 in 5" in earlier notes is low: about 1 in 3 is closer, and every session fits it.

## Cheapest next observations (none touch the stock add-on)
1. Read a real temperature next time, even a crude one: the goggles' `temp_c` is frozen, so use the PC side: a thermometer or IR reading of the goggles at the start and end of a 30-start session, or run one session after the goggles have been off 30+ minutes and one after being on for an hour. Today's guard log (logs/slowstart-goggles.log) has no temperature field; adding the ESP32 or PC-side reading as an extra column costs nothing.
2. Log goggles on-time and the minutes since the previous start for every start (the guard already writes a line per start; add the goggles uptime). Then the existing 50+ start MODE=log run (bandaid next step) answers gap and on-time with no extra work.
3. For a cleaner rate: the planned MODE=log run of 50+ plain starts, randomising the gap (30 s vs 5 min waits) between starts: this gives the first test of gap that this data cannot supply. 40 starts per gap arm would be needed to see 31 % vs 15 %.
4. No further analysis of the existing data is worth doing for position or history: the answer is flat.

##
