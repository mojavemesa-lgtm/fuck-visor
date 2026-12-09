# pairpick-1208: pair 0x03 made usable + per-slice chain pick on the radio add-on (fix29), 2026-12-08 - BUILT + HOST-TESTED, LIVE NOT PROVEN

> **Update 2026-12-09:** Historical, 2026-12-08. Pair-pick (fix29) was not adopted. Current standard: fix32 + settle-gap add-on + L1C2 mute-lock, antenna mask 0x04 (start line `tools/swap_daemon.sh --std fix32`, see README.md). Ignore the "end on fix26/fix30" lines below.

## Dead-Q / 0x03 rate verdict (MEASURED offline, (scratch folder, not in the repo) 14 strong 0x03 + 15 0x0c windows)
- 0x03 is NOT a 30.72 MS/s stream: every 32-bit word is HELD for 2 pair slots. word0 equal over pairs (2k+1,2k+2) in 100.0 %
  of 27 signal windows, word1 equal over (2k,2k+1) in 100.0 % (0x0c neighbours equal 0.05 %). So each chain really is 15.36 MS/s,
  written twice, word0/word1 staggered by one slot. Decimation x2 is EXACT (take every other pair): no filter needed, no aliasing.
  (sim/combine/lanes.py, deadq.py)
- Lane health (R^2 of each lane vs the common FM signal found by CMA, median of windows): 0x0c I0 0.98 Q0 0.98 I1 0.96 Q1 0.96;
  0x03 I0 0.99 Q0 0.49 I1 0.99 Q1 0.00. So in pair mode 0x03 the ANT1 Q lane carries NO signal and the ANT0 Q lane only about half.
- ANT1 hardware Q is ALIVE: single mask 0x02 (ANT1 alone, word0) decoded full-hsync windows live: research/ant4/live/A/wt.csv (private working log)
  mask 0x02 n 175 data windows, hsync>=100 in 39 % (FM needs both I and Q). VERDICT: the dead Q is a property of the 0x03
  pair capture mode (how the radio packs two chains 0+1), NOT a broken ANT1 receiver; also not a read mistake of ours in the
  sense of a wrong offset (I lanes are perfect). Which register would give a clean 0x03 layout: UNKNOWN.
- Consequence for picking: in 0x03 the word1 chain must never be chosen (rms pick chose it 454/467 live because I1 alone
  keeps its rms high). The ANT0 chain in 0x03 is usable but its Q lane is half-corrupt (combine table: decimated ANT0 =
  12/14 picture windows, 2-line SNR 2.7 dB vs 5.3 dB for 0x0c ANT2). So pair 0x03 is at best "ANT0 with a worse Q";
  ARGUED: it cannot beat single 0x01 (clean ANT0) until the 0x03 lane packing is understood. It is made safe/usable, not good.
- Ring limit: IQ_DUMP_MAX 0x1e8000 B (hook_ant4.c:67), so a 0x03 window can only hold 8 ms of unique samples (half of 0x0c).

## Design (fix29 = fix26 + pairpick hook; hook folder sim/hook_pairpick copied from sim/hook_ant4)
Where to decimate: on the M7 (hook). Reason: data is a 2x HOLD, so decimation = read every other pair, zero filter cost;
doing it on the M7 HALVES its uncached reads, atan calls and USB bytes for 0x03 windows. In the daemon it would cost the
full M7 work + 2x bytes for nothing.
Hook (run_fm_demod_cmd only; all other commands byte-for-byte as hook_ant4):
1. hold detect from DATA (not from the mask): over 64 pair-pairs from segment A start, word0 and word1 each must be equal
   across one parity of neighbours (>= 60/64) and differ across the other (all-zero/empty windows => no hold). hold -> stride 2.
2. lane health from the existing 1024-pair rms pass (per-lane energies): chain bad if min(eI,eQ) < max(eI,eQ)/16
   (std ratio < 0.25; measured 0x03 ANT1 Q/I std 0.18, ANT0 0.85, 0x0c ~1.0).
3. pre-check when the mask has >= 2 bits and pick mode = 1: demod 4096 output samples of EACH slot from the middle of
   segment A (same fmd arithmetic, stride as above), count clicks |dphi| > 102 counts (1.6 rad, as combine-1208); a bad lane
   counts 0xffff. Pick fewer clicks; tie -> higher rms. Mode 0 = old rms pick (fix26 exact). Mode 2 = RESERVED for the later
   "add the two together" (EGC) step: today answers as mode 1 and reports mode-used 1 (loud, not silent).
4. Request: a2 = skip_pairs (bits 0-23) | pick_mode << 24.  Reply info (16 B): info0 = rms0_x10 | clk0 << 16,
   info1 = rms1_x10 | clk1 << 16, info2 = slot (bit0) | hold (bit1) | bad0 (bit2) | bad1 (bit3) | mode_used (bits 4-5) |
   rb mask (8-15) | rb en (16) | mask used (24-31) [bits 8-31 as ant4], info3 = nA. In hold mode nA/nB are SAMPLES after x2.
Daemon fix29 (copy of fix26): accept info2 bits 1-5; rms = info & 0xffff; hsync score uses the real line count (hold
window = half: h_gain*100/80); wt.csv gains hold,pick,clk0,clk1,bad0,bad1; `set-pick rms|pre` (default pre); 0x03 accepted
by set-auto4 as before (default candidate list unchanged).

## Built (worker)
Files: sim/hook_pairpick/{hook_pairpick.c,s2_pairpick.h,hosttest.c,+ant4 copies}, sim/s2_sdr_daemon_fix29.c, sim/build29.sh,
sim/fix29_hosttest.{sh,c}, bin/s2_sdr_daemon.fix29, (private working log) bin/s2_ap_hook_g3.pairpick.bin (private working log) (also copied to OpenDJI sdr/; sdr/s2_ap_bringup.py got an
`ODJI_HOOK=pairpick` block, backup s2_ap_bringup.py.bak-20261208-pairpick, outside the repo), tools/swap_daemon.sh (fix29 case + AMASK; backup in scratch/fix29).
sha256: daemon.fix29 1c43dcae571eff3b3932742581812a00f88fe0e137ff64d2b3f9c5fbaf12f160; hook blob: see bin/SHA256SUMS. (private working log) Blob 6323 B (ant4 5383, m7fast 8999; linker limit 24K).
Recipe proof: hook_ant4.c rebuilt with the notes line is byte-identical to s2_ap_hook_g3.ant4.bin.
Tests: fix29_hosttest (all fix26 tests PASS: "fix29 AUTO4 tests: PASS (mask 0)", "RESULT: PASS (order/seq)"; test 2 row-tail check moved to the last 15 columns).
hook host test summary lines:
  summary(strong = rms_x10 >= 5000): mode0-identity 41 windows; (b) 0x03 strong windows 14, hold 14, 0x0c hold 0; (c) 14/14; (d) 15/15 (mean clicks ANT2 0.8 vs ANT3 42.0)
  (e) 0x03 hsync % of lines: pick+decimated 89.0 % (12/14 picture windows >= 63.5) vs rms-picked undecimated 14.1 % (0/14)
  timing: pre-check 58 us vs full-window demod (15360 samples) 109 us on host; ~3.3 % of a real 245760-pair window
  pairpick hook tests: PASS
Deviations: (1) the saved captures are 15360 pairs (122880 B), not 30720. (2) "signal window" = rms_x10 >= 5000 (the 14+15 strong windows); the 66 other windows
are weak/noise/dead-phase (rms_x10 < 4000): 39/40 weak 0x03 windows still show hold, 0 of the 0x0c ones; there ANT1 is NOT marked bad and the click pick
chooses by clicks on noise (not asserted). (3) Pre-check uses the longer of segment A/B (design said A). (4) rms/DC pass moved into the header (pp_measure) so the test runs the same code.
(5) Clicks in the info are 16 bit with 0xffff = lane bad; mode 1 with a single-bit mask reports mode_used 0. (6) No new daemon-level unit test for hold/clk fields beyond the wt row column check.
Risks: not run on the goggles; hold stride-2 on 0x01/0x02 single masks is data-driven (slot1 content unknown there); click clk0 on mixed noise is not meaningful.

## Status labels (2026-12-08, re-checked by the lead after the worker)
- MEASURED (offline, captures (scratch folder, not in the repo): 14 strong 0x03 + 15 strong 0x0c windows, strong = rms_x10 >= 5000,
  41 non-hold windows for the identity test, 40 weak 0x03 windows): 0x03 = 2x hold; ANT1 Q dead in pair mode; mode 0 = fix26 exact;
  hold found 14/14 strong 0x03, 0/15 0x0c; mode 1 picks ANT0 + marks ANT1 bad 14/14; picks ANT2 15/15 on 0x0c (clicks 0.8 vs 42.0);
  decimated + picked 0x03 decode 89.0 % hsync (12/14 picture windows) vs 14.1 % (0/14) for the old rms-picked undecimated decode.
  Re-run by the lead: `pairpick hook tests: PASS`, fix29 host test `fix29 AUTO4 tests: PASS`, `RESULT: PASS (order/seq)`.
- MEASURED live earlier (research/ant4/live/A (private working log)): single mask 0x02 gives pictures (39 % of 175 data windows hsync >= 100) -> ANT1 Q is
  alive in hardware. Dead-Q VERDICT: a pair-mode (0x03 packing) artifact, not hardware; the register that would give a clean
  0x03 layout is UNKNOWN.
- ARGUED: pre-check costs ~3.3 % of M7 time per full window (7 % on hold windows; host ratio 66 us vs 124 us scaled to 245760 pairs).
  ARGUED: 0x03 can at best equal 0x01 (it is ANT0 alone after the pick, and only 8 ms of unique samples per window because the
  ring IQ_DUMP_MAX 0x1e8000 holds 245760 pairs = 122880 unique). So 0x03 is now SAFE and USABLE, not GOOD.
- NOT PROVEN: anything on the goggles. Default stays fix26 ANT2 fixed; fix29 is NOT the standard (decided after the live test).

## AUTO with 0x03
The default AUTO list is unchanged (04 08 01 02 0c). To try 0x03 in AUTO on fix29: `set-auto4 0x04 0x08 0x01 0x03 0x0c` then
`set-amask 0` (set-auto4 accepts 0x01..0x0f, max 5 candidates). Only worth it if the live test below shows 0x03 >= 0x01.

## Live test plan (goggles free; each run = fresh swap, < 100 s daemon uptime; ESP colour bars at gain 17; same session)
```
cd <repo root>
adb push bin/s2_sdr_daemon.fix29 (private working log) /data/local/tmp/s2_sdr_daemon.fix29   # sha256 1c43dcae571e...f160
# hook blob: swap_daemon.sh fix29 case sets ODJI_HOOK=pairpick (bin/s2_ap_hook_g3.pairpick.bin, (private working log) already in OpenDJI sdr/)
P=research/pairpick/live/run_one29.sh (private working log)          # DIR AMASK [cmd] [FIX]; 40 s segment, dump wintime, pull wt.csv
$P r26_04  0x04 ''            fix26   # baseline: fix26 ANT2 fixed (the standard)
$P r29_04  0x04                       # fix29, ANT2: must equal the baseline (mode 0 path for single masks)
$P r29_03  0x03                       # the pair: expect hold=1 rows, pick slot0, bad1=1, pictures > 0 (fix26 gave 0)
$P r29_01  0x01                       # ANT0 alone: what 0x03 should match
$P r29_0c  0x0c                       # pair 2+3, pick mode pre (default)
$P r29_0cr 0x0c 'set-pick rms'        # same, old rms pick: compare picture/s and clk0/clk1
$P r29_auto 0 'set-auto4 0x04 0x08 0x01 0x03 0x0c'   # AUTO with 0x03 in the list
$P r26_04b 0x04 ''            fix26   # baseline again (drift check)
for d in research/pairpick/live/r* (private working log); do echo $d; python3 research/ant4/live/score_live.py (private working log) $d; done
# per run, from wt.csv last columns: share of hold=1, pick (slot) counts, median clk0/clk1, bad0/bad1
```
Pass marks: r29_04 within noise of r26_04/r26_04b (picture/s); r29_03 picture/s > 0 and near r29_01; r29_0c (pre) >= r29_0cr (rms);
no daemon errors in tail.txt; rb_mask == request. Weak-signal check (from combine-1208 step 1): repeat r29_0c, r29_0cr and r26_04 at
weak ESP gain (0..6, or TX turned away until ANT2 alone is ~4 pic/s): the pre-check only matters there. Raw-capture spec for the
later add-the-two step (EGC, pick mode 2, reserved): daemon stopped, fresh s2_ap_bringup, bw 4, tune 095e, mask 0x0c,
`s2_usb3_ctl iq F 0x1e0000 0x00103100 c ffff` x 60 per level at gain 17 and at the weak level; also 0x04, 0x08, 0x02 singles;
save under a disk with free space and re-run python3 sim/combine/run_table.py on them.
End EVERY session with the standard:
```
tools/swap_daemon.sh --std fix26
```

## Risks
- Weak windows: pick and lane check run on noise (ANT1 not marked bad on weak 0x03 windows; 39/40 weak windows still show hold).
- Single masks 0x01/0x02: hold is decided from the data; what slot1 holds there is unknown -> r29_01 must not lose pictures vs fix26.
- 0x03 has only 8 ms unique samples per window; still no better than 0x01 (ARGUED).
- tools/swap_daemon.sh and OpenDJI sdr/s2_ap_bringup.py were edited for this (fix29 case + pairpick block added; backups
  (scratch folder, not in the repo) and s2_ap_bringup.py.bak-20261208-pairpick).
- No daemon-level unit test of the new wt.csv columns (checked only by the hook host test and the fix26 regression set).

## Reused / Adapted / New
- Reused: sim/hook_ant4 (copied whole to sim/hook_pairpick), s2_fm_disc.h discriminator, fm_cvbs_demod_fix9.c, fix26 daemon + host tests,
  score_live.py, ant01/ac captures.
- Adapted: hook_ant4.c run_fm_demod_cmd -> hook_pairpick.c (stride, pick); fix26 -> fix29 (pick mode, info decode, hold score);
  research/ant4/live2/run_one.sh (private working log) -> research/pairpick/live/run_one29.sh (private working log) (FIX arg, own folder).
- New: s2_pairpick.h (hold detect, lane health, click pre-check), sim/combine/deadq.py, lanes.py, hook hosttest.c.

## Merged build fix30 (2026-12-08 ~09:15, offline only; live NOT run)
fix30 = three-way merge of fix28 (m7fast, committed 33d8a3c) and fix29 (pairpick) over fix26; hook m7pick = m7fast + pairpick over ant4.
- `git merge-file` merged both with only 3 conflicts: hook includes (both kept), and the two radio request lines in the daemon.
- Request routing (new `req_cmd`/`req_a2`): a SINGLE-antenna mask (0x04, 0x08, ...) sends cmd 18 with fix28's exact words
  (a2 = skip | m7 mode << 24); a PAIR mask (0x0c, 0x03) sends cmd 16 = the pairpick path (a2 = skip | pick mode << 24).
  Both encodings use a2 bits 24+, so a pair cannot ride on cmd 18 without a new bit layout.
- NOT merged: the fast LDM read (mode 2) is NOT used by the pair path or the 4096-sample pre-check; they keep the plain
  per-sample reads (pp_fmd_run stride 1/2, pp_measure, pp_decide). Reason: the fast reader is ARM asm (LDM of 4 consecutive
  pairs); the hold path's stride 2 and the pre-check need a new variant that cannot be host-tested (m7 hosttest needs an ARM
  target) in the time. Expected cost: pair runs are no faster than fix29. `set-m7` only affects single masks.
- Ported: fix28's working-tree stack fix (write_analog_status buf 512 -> 2048, daemon died at ~12 s); it was NOT committed in
  fix28 at merge time. Defaults: set-m7 2, set-pick pre.
- Hook blob 9967 B (m7fast 8999, pairpick 6323): bring-up copies (size+0xfff)&~0xfff = 0x3000, still the same 0x3000; .bss
  69648 B at the same address as m7fast/pairpick (no layout change). Headers s2_fm_disc*.h / s2_pairpick.h byte-identical to
  their source folders, so the m7fast and pairpick hook host tests still apply.
- Host tests (sim/fix30_hosttest.sh, captures: synthetic fake-USB payload + the fix29 test's synthetic windows):
  fix28 m7 USB/fallback test on fix30's own block "PASS (162832 payload bytes, synthetic)"; new "fix30 routing tests: PASS"
  (0x04/0x08 -> cmd 18, a2 = fix28's fm_a2 byte for byte; 0x0c/0x03 -> cmd 16 + pick bits); "fix25 unit tests: PASS",
  a4 tests 1-8 PASS, "fix30 AUTO4 tests: PASS (mask 0)", "RESULT: PASS (order/seq)". 0 FAIL lines.
- Files: sim/s2_sdr_daemon_fix30.c, sim/build30.sh, sim/fix30_hosttest.{c,sh}, sim/hook_m7pick/, bin/s2_sdr_daemon.fix30 (private working log)
  (e0dc7b7f...), bin/s2_ap_hook_g3.m7pick.bin (private working log) (5a6e0965..., also in OpenDJI sdr/), tools/swap_daemon.sh fix30 case,
  OpenDJI sdr/s2_ap_bringup.py ODJI_HOOK=m7pick block (backups in (scratch folder, not in the repo)).

### fix30 live test plan (about 20 min; ESP colour bars at gain 17; each run = fresh swap, 30 s, < 100 s uptime)
```
cd <repo root>; P=research/pairpick/live/run_one29.sh (private working log); export SEG=30
$P f30_26_04  0x04 ''            fix26   # 1 baseline: fix26 ANT2 (the standard)
$P f30_04     0x04 ''            fix30   # 2 fix30 ANT2, m7 2 (default): must be >= baseline
$P f30_0c     0x0c 'set-pick pre' fix30  # 3 pair 2+3, pre-check pick
$P f30_03     0x03 ''            fix30   # 4 pair 0+1 (hold decimation)
for d in research/pairpick/live/f30_* (private working log); do echo $d; python3 research/ant4/live/score_live.py (private working log) $d; grep -a -i 'm7\|error\|fallback' $d/tail.txt; done
```
Label each run GOOD start (> 7.7 pic/s, notes/bimodal-1208.md) or BAD start before comparing; a BAD start is re-run once.
Check: run 2 peek/status shows m7=2 (not off-FALLBACK) and total_s < 100; runs 3/4 show cmd-16 rows with hold/pick columns.
End on the best equal-or-better build: if run 2 >= run 1 and no fallback, finish with `$P f30_end 0x04 '' fix30`
(or the pair mask if 3/4 beat 2); otherwise end with `$P f30_end 0x04 '' fix26` (the standard).

## fix30 live (2026-12-08 09:17-09:31; ESP colour bars; fresh swap each, 30 s segment, uptime 42-43 s at capture)
Script: research/pairpick/live/run_one30.sh (private working log) (= run_one29.sh + status.txt grab). Scores: score_live.py + research/m7live/hdrend.py. (private working log)
Step 1: the fix28 fallback fix (33d8a3c) was ALREADY in fix30 (merged after it); the only later fix28 change (007df34, status
buf 512->2048) was already ported. Nothing to port; fix30_hosttest.sh re-run: 0 FAIL. swap_daemon.sh fix30 case was already
committed. stall_logger.sh ladder a now re-sends set-amask for fix3x too (commit eadfb4f).
MEASURED (run, build, mask, start, win/s, pic/s, median header->end ms):
- f30_a28   fix28 0x04       GOOD 24.9 10.42 37.4
- f30_b30   fix30 0x04       GOOD 21.7  9.83 37.2
- f30_c0c   fix30 0x0c pre   (pair) 23.5  7.82 47.9   m7_fast_n=81 only (pair path = plain cmd 16)
- f30_d03   fix30 0x03       (pair) 33.9  5.98 37.8   weak 34 %
- f30_e1_30 fix30 0x04       BAD  25.8  3.29 36.1
- f30_e2_28 fix28 0x04       GOOD 22.7 10.08 37.4
- f30_e3_30 fix30 0x04       GOOD 22.9  9.56 37.0
- f30_e4_28 fix28 0x04       BAD  23.3  4.26 36.4
- f30_f_auto fix30 AMASK=0   BAD-like 24.6 4.31 36.4  (mask 4: 513, 2: 100, 1/8/12: 5-6 each)
- f30_g_30  fix30 0x04       BAD  23.2  4.82 36.2
- f30_h_28  fix28 0x04       GOOD 23.9  9.91 37.2   <- left running
All runs: m7=2, no fallback, no daemon death, no frozen frame, usb_resync only the startup drain.
- Good starts: fix28 mean 10.14 pic/s (9.91-10.42, n=3); fix30 9.70 (9.56-9.83, n=2): ranges do not overlap, fix30 ~4 % lower.
  Bad starts: fix28 4.26 (n=1); fix30 4.06 (3.29, 4.82). win/s equal (fix28 23.6 vs fix30 23.5 mean); header->end equal (~37 ms).
- ARGUED: the 4 % good-start gap may be noise (n=2-3) but it is never in fix30's favour -> doubtful -> ended on fix28 mode 2,
  logger FIXV=fix28 (09:31). Pairs: 0x0c costs +11 ms header->end and fewer pictures; 0x03 many weak windows; neither beat ANT2.
- NOT PROVEN: whether fix30 single-antenna is really slower (more like-for-like good starts needed); pair path without the fast
  read (cmd 16 plain) is the likely reason 0x0c is slow (ARGUED, m7_usb_cyc_avg 9.8M vs ~2.7M).

## fix30 vs fix28 repeats (2026-12-08 09:38-09:50; ESP colour bars; ANT2 mask 0x04, m7 2; fresh swap each, 30 s, uptime ~42 s)
Script: research/pairpick/live/run_one30.sh (private working log) via rep_loop.sh (alternating), scores score_live.py. Loop stopped after run 5 on
the coordinator's change of priority (09:44: offline analysis says the gap is run-to-run noise) -> 3 fix30 + 2 fix28 new runs.
MEASURED (run, build, start, win/s, pic/s):
- f30r_1_30 fix30 BAD  24.0  4.05
- f30r_2_28 fix28 GOOD 23.8 10.66
- f30r_3_30 fix30 GOOD 24.6  9.88
- f30r_4_28 fix28 BAD  24.3  3.93
- f30r_5_30 fix30 BAD  24.5  4.44
All five: wintime amask {4} rb_mask {4} a4_act 0 for every window (fixed ANT2 during the segment).
Pooled with a28, b30, e1-e4, g30, h28 (good = > 7.7 pic/s):
- Good starts: fix28 mean 10.27 (9.91-10.66, n=4); fix30 mean 9.76 (9.56-9.88, n=3). Gap ~5 %, ranges still just apart.
- Bad starts: fix28 4.10 (3.93-4.26, n=2); fix30 4.15 (3.29-4.82, n=4). Good-start share: fix28 4/6, fix30 3/7.
- ARGUED: n=3-4 cannot separate a 5 % gap from start-to-start spread; fix30 stays the standard for now. NOT PROVEN either way.

### Antenna mask "switching by itself" (MEASURED from peek.txt + daemon source sim/s2_sdr_daemon_fix30.c ~2761)
- The daemon starts in AUTO4 (g_amask_ovr=0) and ignores analog.cmd lines that exist at its start; swap_daemon.sh sent
  set-amask only after set-mode + 6 settings, ~12 s after daemon start. AUTO4 runs in that gap.
- Observed switches: 09:11:10 0x04->0x08, 4 s after the m7live/d2 start, 5 s before set-amask landed (start-up gap);
  09:28:21 0x04->0x02 inside f30_f_auto (AMASK=0 on purpose). No switch during any fixed-mask segment.
- Peek can't tell fixed 0x04 from AUTO4-at-0x04: the log line prints only when the value changes, and the value stays
  0x04 when set-amask 0x04 arrives. The wintime a4_act column is the real check.
- Logger: ladder a sends set-amask ${AMASK:-0x04}; ladder d calls swap_daemon.sh, which defaults to 0x04. So no AUTO by
  mistake from a logger restart. Only the start-up gap was there.
- FIX (tools/swap_daemon.sh, backup .bak-20261208-amask): with --std on fix25..fix3x, set-amask goes in the same write
  as set-mode (before capture starts). The later send stays. Default 0x04; AMASK=0 = AUTO4. MEASURED after the fix: peek
  shows "amask applied to capture request = 0x04" from the first line (f30ab_1).

### Bad start: arm path vs radio path (coordinator question; research/pairpick/live/armradio_bad.sh (private working log) + score_armradio.py)
Fresh fix30 ANT2 start, radio locked rate at 18-22 s uptime, then set-demod arm 20 s, then set-demod radio 20 s, one wintime.
Strong = gain_b3 0x2b; "sync" = windows with hsync >= 50.
MEASURED f30ab_1 (BAD, locked 5.2/s; arm 20 s / radio 20 s, uptime 62 s at end):
- arm:   strong 53, sync 22 (42 %), hsync median 2;  low-gain 52, sync 21 (40 %)   [arm rows are all class 3, no picture count]
- radio: strong 98, sync 7 (7 %), picture 6 %, hsync median 1;  low-gain 104, sync 85 (82 %); 4.09 pic/s
MEASURED f30ab_2 (GOOD start, locked 11/s, used as the reference; arm 14 s / radio 14 s, uptime 78 s):
- arm:   strong 37, sync 35 (95 %), hsync median 67;  low-gain 34, sync 24 (71 %)
- radio: strong 78, sync 71 (91 %), picture 85 %;  low-gain 76, sync 57 (75 %); 8.62 pic/s
- The arm path DOES fill the window log on fix30 (radio column 0, about 7 windows/s, class always 3).
- ARGUED (n=1 each): in a bad start the arm path gets some strong windows back (42 % vs 7 % on radio), but well below
  the good-start arm level (95 %). Its low-gain windows are also worse (40 % vs 71 %). So the samples themselves are
  degraded in a bad start: mainly the front end / per-boot calibration. The radio demodulator makes the strong windows
  worse still, but it is not the whole cause. Needs a second bad-start run before building on it.
END STATE (MEASURED 09:49): fix30 --std (new swap script), mask 0x04 sent with set-mode, m7=2, demod_radio_frames 90->192 in 4 s,
logger FIXV=fix30 started 09:49:30, rate.log "09:49:40 HEADREAD healthy ok 7/7". Undo: pkill -f '[s]tall_logger';
tools/swap_daemon.sh --std fix28; logger with FIXV=fix28.

## fix31 fast pair read (2026-12-08, offline only; NOT run live yet)
Cause (ARGUED, from the probe costs in notes/m7-speed-1208.md): pair masks went to cmd 16, which reads the uncached ring one LDR (50.1 cyc) per sample, for the demod AND the 4096-sample/slot click pre-check. Live today: 0x0c 7.82 pic/s (+11 ms header-to-end), 0x03 5.98 pic/s, ANT2 (cmd 18 LDM8) ~10 pic/s.

Design:
- Hook blob m7pick2 (sim/hook_m7pick2/, bin/s2_ap_hook_g3.m7pick2.bin, (private working log) 11859 B < 0x3000 copied by the bring-up; m7pick was 9967 B). NEW cmd 20 CMD_FM_DEMOD_PAIR_FAST. a2 bits 0-23 skip_pairs, bits 24-25 read_mode (0 LDR, 1 LDM4, 2 LDM8), bits 26-27 pick_mode, bits 28-31 must be 0 (else reply status 0xdead0002 len 0). An old blob answers 0xdead0001 len 0. Both are refused by the daemon as "short" -> pairs fall back to cmd 16.
- Reply = cmd-16 pairpick layout + 20-B trailer {0x50374658 'XF7P', read_mode_used | hold<<8 | bit31 no-DWT, cyc_demod, cyc_usb, cyc_pre (pf_decide only)}.
- cmd 16 and cmd 20 share ONE body (run_fm_demod_pp, fast=0 is the old cmd 16: pick bits 24-25, per-sample reads, no trailer); a separate copy made the blob 12895 B (> 0x3000). cmd 18 (single masks) untouched. g_stream_buf now aligned(32) (.bss).
- Reader (sim/hook_m7pick2/s2_pairfast.h): stride 1 (0x0c) = existing fmd_run_fast LDM8. Stride 2 (0x03 hold) = 8 pairs per 2 x LDM8, the 4 wanted words picked IN REGISTER (OFF = 2*(idx&1)+slot, 4 compile-time variants). Chosen over scratch-then-pick: same bursts, scratch only adds stores + reloads. Mode 1 on stride 2 runs per-sample and reports 0 (LDM4 x4 = 286 cyc > 4 LDR = 200).
- Pre-check pf_decide = pp_decide with the fast runner; click count reads tmp as 32-bit words (.bss uncached: ~100k -> ~25k cyc per slot, ARGUED).
- Daemon fix31 (sim/s2_sdr_daemon_fix31.c, bin/s2_sdr_daemon.fix31 (private working log)): pairs ask cmd 20 when g_m7 >= 0 && g_pf; a2 = skip | g_m7<<24 | pick<<26. Any cmd-20 failure -> pf_fall_back (loud stderr, g_pf = 0, pairs use fix30's exact cmd-16 words; single masks keep cmd 18). analog.cmd `set-pf on|off`; status line `pf=on|off|off-FALLBACK pf_n pf_demod_cyc_avg pf_pre_cyc_avg pf_usb_cyc_avg pf_mode_used` + `pf_fallback_reason=`. `m7-failtest` also hits a cmd-20 reply if that comes next.

Tests (all PASS 12-08):
- sim/hook_m7pick2/hosttest.c (host, C gather): T1 pf_fmd_run == pp_fmd_run, 80 real ant01/ac captures, 30720 runs (stride/slot/read mode 0-3/start/wrap/chunks/dst misalignment); T2 pf_decide == pp_decide, 8640 decisions (masks 03/0c/04, pick 0-2, wrap segments); T3 synthetic rings sizes 3..15361 hold/no-hold, 13368 checks.
- qemu Cortex-M7 harness (sim/hook_m7pick2/qemu/run.sh 40, mps2-an500, REAL LDM inline asm, captures via semihosting): same T1/T2/T3 on all 80 captures: PASS (first try). qemu checks correctness only, not timing.
- sim/fix31_hosttest.sh: fix28 m7 USB/fallback PASS, fix25 unit PASS, fix31 routing PASS (single masks = fix30 words in 5 states; pairs cmd 20 exact bits; after pf_fall_back / set-pf off / set-m7 off = fix30 cmd-16 words), fix31 cmd20 trailer PASS, fix30 AUTO4 PASS, wintime PASS, RESULT PASS (order/seq).

Expected savings, read requests per window (245760-pair ring). MEASURED request counts on the harness, cycles ARGUED from the probe costs:
- stride 1 (0x0c): 245760 LDR (12.31M cyc, 50.1/sample) -> 61439 LDM8 + 4 LDR (4.67M, 19.0/sample). Main demod is ~162816 samples -> about 5.0M cyc = ~8.7 ms at 579 MHz, matching the +11 ms gap; pre-check is about 0.4M more.
- stride 2 (0x03): 122880 LDR (6.16M, 50.1/sample) -> 61438 LDM8 (4.67M, 38.0/sample) = 1.5M saved per full ring. For the ~81408 samples sent, about 1.0M = ~1.7 ms; the pre-check is about 0.1M more. 0x03's bigger slowness is mostly elsewhere; expect only a small gain there.
- Live check: pf_demod_cyc_avg / pf_pre_cyc_avg vs the cmd-16 numbers.

Before the live run, add these lines (not yet added):
- tools/swap_daemon.sh, next to the fix30 case (line 17):
```
  fix31*) export ODJI_HOOK=m7pick2; BR=--onradio; echo "hook blob: m7pick2 (fix31 fast pair read)";;
```
- In the bring-up script, copy the existing `m7pick` hook-name block 1:1 as `m7pick2`, pointing at `bin/s2_ap_hook_g3.m7pick2.bin (private working log)` (11859 B, copy size 0x3000 as m7pick). The block was not found by grep in tools/*.py, so it must be located first.
- Undo: swap fix30 (blob m7pick), or `set-pf off` at runtime.

15-minute live plan (each run: a FRESH swap, 30 s capture, started under 100 s uptime; label each start good/bad from the first 10 s: good = pic/s within 20 % of the run's settled rate and no `*FALLBACK`):
1. fix30 ANT2 baseline (`swap fix30`, ANT2 single): pic/s, m7_demod_cyc_avg.
2. fix31 ANT2: must equal run 1 within noise (single masks are byte-identical requests). pf_n stays 0.
3. fix31 0x0c, pick pre: expect pic/s 7.8 -> ~9.5+, header-to-end gap -11 -> ~-2 ms, pf=on, pf_mode_used 0x2, pf_n rising.
4. fix31 0x03, pick pre: expect pf_mode_used 0x102 (hold), a small gain over 5.98.
5. If time is left: in run 3 or 4 use `set-pf off` for 10 s to get the same-boot A/B. Any `pf=off-FALLBACK` -> read pf_fallback_reason, keep the stderr.
