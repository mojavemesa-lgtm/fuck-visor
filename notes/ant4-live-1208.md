# ant4-live-1208: live bench test of fix25 (4 antennas + AUTO), 2026-12-08
Two fresh swaps (each run < 100 s uptime), 15 s per segment (3 s head / 1.5 s tail trimmed), colour-bar TX left on.
Scoring: class 2 = picture, same as ant23-clean (research/ant3/antog5.py (private working log)), per-mark version research/ant4/live/score_live.py (private working log) (also checks amask/rb_mask/rb_en/a4_act).
Raw: research/ant4/live/A (private working log) (run 1) and B (run 2): wt.csv, marks.txt, peek_amask.txt, tail.txt.

| segment | win/s | picture win/s | picture % | rb_mask == request | rb_en |
|---|---|---|---|---|---|
| 0x04 (ANT2) run A | 23.2 | 8.86 | 38 | yes (all 243) | 1 |
| 0x01 | 22.6 | 6.57 | 29 | yes | 1 |
| 0x02 | 21.8 | 4.28 | 20 | yes | 1 |
| 0x08 | 22.4 | 7.37 | 33 | yes | 1 |
| 0x03 | 28.6 | 0.00 | 0 | yes | 1 |
| 0x0c | 20.9 | 7.67 | 37 | yes | 1 |
| AUTO seg 1 (set-amask 0) | 23.3 | 7.90 | 34 | rb follows amask (12:229, 3:16) | 1 |
| AUTO seg 2 | 24.5 | 7.32 | 30 | 12:237, 3:21 | 1 |
| 0x04 (ANT2) run B | 23.9 | 8.75 | 37 | yes | 1 |

AUTO: 2 "auto4 switch" lines in the log, both at the same instant (0x0c->0x03 why=drop, then 0x03->0x0c why=drop, 0.2 s apart); settled on 0x0c (ANT2+ANT3). The other 3/16-ish windows on 0x03 are the 1/16 probes.
AUTO (avg ~7.6/s) vs fixed ANT2 (8.8/s): lower by ~14%, ANT2 alone best; 0x03 (ANT0+ANT1) gives no pictures at all. Single runs, noise not measured.
Read-back: OK for all requested masks. Mask 0x0f seen in older peek lines is from an earlier run, not this one.
End state: fix19 restored (md5 1c8e648df96f on the goggles = bin/s2_sdr_daemon.fix19 (private working log)), stall_logger restarted FIXV=fix19, pictures flowing (pic 25% after 25 s).
Undo of anything: tools/swap_daemon.sh --std fix19 (already done).
