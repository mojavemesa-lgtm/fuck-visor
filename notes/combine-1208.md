# combine-1208: combining two RX chains (pair masks 0x0c / 0x03), 2026-12-08 - offline done, research + daemon build NOT done

## One worker per chain (owner idea, answered first)
Question: with a pair mask, could worker 0 decode chain A and worker 1 chain B of the SAME window, then publish the better one?
1. Does the daemon's buffer hold both chains? NO. On the radio path (CMD_FM_DEMOD, the only path in use) the M7 hook
   reads both words only for 1024 strided pairs to get rms/DC (sim/hook_ant4/hook_ant4.c:671-697), picks ONE slot
   (`slot = rms[1] > rms[0]`, :697) and runs the discriminator on that slot only (fmd_run reads `src[2*idx+slot]`,
   s2_fm_disc.h:60). Reply = 16-B info {rms0_x10, rms1_x10, slot word, nA} + int8 baseband of the chosen chain
   (fix26.c process_radio_frame :1613-1625). rms0/rms1 at fix26 ~708 are just the two levels, not samples.
   Both sample streams exist only on the RAW path (s2_usb3_ctl iq / CMD_IQ_CAPTURE: 8 B per pair, word0 = slot0 [I,Q]
   int16, word1 = slot1 [I,Q]; 1.97 MB per 16 ms window = 12x the radio reply) - far too big for the link.
2. CPU: the A-side (daemon) is NOT the limit. Saved runs (research/ant4/live/B/wt.csv, (private working log) live2/fixed04/wt.csv): data
   window dem_us p50 32.2 ms (p90 35 ms), empty windows 3 us; 10.5-11 data windows/s -> demod busy 0.37 core-s per s
   (2 workers ~18 % each). Decoding both chains = ~0.74 core-s/s, still fits two workers.
   The real limit is the M7 + link: data window request->header 18.4 ms (capture), header->end 45.6 ms (M7 reads +
   discriminator + USB of 162832 B). M7 uncached reads ~3.6 M pairs/s. Sending both chains = 2x M7 reads and 2x bytes:
   expected ~45 -> ~90 ms per data window, i.e. ~40 % fewer windows/s (the 0x0f 4-chain test already showed this:
   reply 81 -> 188 KB, windows/s halved, notes/ant3-test-1208.md:18). So "one worker per chain" costs ~40 % rate
   unless the M7 can read both words in one 64-bit access at the same cost (LDRD; NOT measured - first live microbench).
3. `struct diversity_ctx div` (fix26.c:1413-1467, 1711): the OLD 2-antenna diversity: diversity_probe() sends
   CMD_SCAN_CH (a separate ~6 ms ANT2+ANT3 capture, retune, rms only) and flips active_ant 0x04<->0x08 on >= +3 dB x2
   probes or +6 dB at once. It is OFF in fix26 (A4_OLDPROBE 0, fix26.c:561; it cost ~25 % fps); AUTO4 replaced it.
   It never decodes; it compares rms only.
Verdict: the idea is sound in the daemon (CPU is free), but the bytes are not; the cheap form of the same idea is to
make the SELECTION on the M7 by sync/demod quality (see below), so only one chain is sent.

### Follow-up: 3 workers, score both chains, render only the winner (owner: "we have a third core")
- The A53 side has room: 4 cores, set-workers 1|2|3 exists in fix26; today's data window costs dem_us p50 32 ms
  (saved wt.csv runs above) and arrives every ~45-90 ms, so a 3rd worker (or a cheap hsync-only pass on chain B) fits.
- The blocker is upstream: the M7 add-on (CMD_FM_DEMOD) returns ONE chain's int8 baseband. It CAN be changed to
  return both (call fmd_run twice, slot 0 then slot 1, reply = info + A0 + B0 + A1 + B1, nA0/nA1 in info), but every
  data window then costs 2x M7 reads/atan and 2x bytes. Measured today (B/wt.csv, data windows): request->header 18.4 ms,
  header->end 45.6 ms for 162,832 B => estimate with both chains: header->end ~90 ms, data window ~108 ms instead of
  ~64 ms, so ~35-40 % fewer data windows/s, whatever the number of A53 workers (0x0f test: same effect, windows/s halved).
  ESTIMATE, split between M7 reads, atan and USB not measured; if a 64-bit LDRD of both words costs the same as one
  32-bit read, the read part would not double (worth a 1-line M7 microbench in the live step).
- Cheaper form that keeps today's rate: let the M7 do the "score both" step on a few lines only. Before fmd_run,
  discriminate ~4 lines (4096 pairs, 2.5 % of a window) of EACH slot and score them (sync-tip count / envelope
  flatness / click count), then demod+send only the winner. Cost ~+1-2 ms M7 per data window (~2-3 %), 0 extra bytes,
  0 A53 cost. The A53 then decodes as today (2 workers enough; a 3rd only matters if both chains are sent).
- So: 3 workers + both chains = picture choice by full decode at ~-35-40 % window rate; M7 pre-score = same choice
  (if the short score predicts the full one; checked offline below) at ~-2 % rate. Offline numbers below decide.

## Data used
Only saved two-chain raw samples found: <scratch>,c}.bin (tools/live_ant01_check.py,
2026-12-08 01:50; 40x mask 0x03 + 40x mask 0x0c alternating, 0x1e000 B = 30720 pairs each, int16 [I0,Q0,I1,Q1],
ESP bars at gain 17 = STRONG signal). ~1/3 of captures carry signal (dead third): 15 windows 0x0c, 14 windows 0x03.
research/ant3, (private working log) research/ant4 (private working log) hold only wt.csv/peek logs (no samples). captures/run9_iq dumps are single-chain.

## Offline table (real run: python3 sim/combine/run_table.py; decode = hook discriminator + daemon demod fix9 via
sim/combine/hs_score.c, state kept across windows; copy in sim/combine/table_ant01.md)
| mask | method | windows | hsync % of lines (mean) | picture windows (>=63.5 %) | 2-line-repeat SNR dB mean | median | FM clicks/window |
|---|---|---|---|---|---|---|---|
| 0x0c | A (ANT2 alone) | 15 | 63.6 | 14 | 5.3 | 6.3 | 16 |
| 0x0c | B (ANT3 alone) | 15 | 63.6 | 14 | 5.6 | 6.5 | 184 |
| 0x0c | sel/window by rms (hook today) | 15 | 63.6 | 14 | 5.3 | 6.3 | 16 |
| 0x0c | sel/window by M7 pre-score (4096 pairs clicks) | 15 | 63.6 | 14 | 5.3 | 6.3 | 16 |
| 0x0c | sel/window by full decode (oracle, 3-worker idea) | 15 | 63.6 | 14 | 5.3 | 6.3 | 16 |
| 0x0c | sel/line by envelope | 15 | 63.6 | 14 | 5.4 | 6.3 | 28 |
| 0x0c | EGC (phase-aligned equal-gain sum) | 15 | 63.6 | 14 | 5.5 | 6.5 | 65 |
| 0x0c | MRC (phase-aligned, w=1/noise) | 15 | 63.6 | 14 | 5.6 | 6.6 | 124 |
| 0x03 | A (ANT0) as the daemon sees it (15.36 assumed) | 14 | 16.8 | 0 | 2.2 | 3.7 | 841 |
| 0x03 | B (ANT1) as the daemon sees it | 14 | 0.0 | 0 | 1.8 | 2.0 | 1129 |
| 0x03 | sel/window by rms (hook today) | 14 | 16.8 | 0 | 2.2 | 3.7 | 841 |
| 0x03 | A (ANT0) decimated x2 -> 15.36 | 14 | 89.0 | 12 | 2.7 | 3.8 | 806 |
| 0x03 | B (ANT1) decimated x2 | 14 | 0.0 | 0 | -2.0 | -2.1 | 1115 |
| 0x03 | EGC of decimated A+B | 14 | 88.1 | 12 | -0.4 | -0.1 | 904 |
Reading: hsync % = daemon hsync gain / lines in window; it saturates at 20 per 2 ms window (63.6 %) for every 0x0c
method, so on this strong capture ALL 0x0c methods tie with ANT2 alone (14/15 picture windows). The 2-line SNR is capped
at ~6 dB by the ESP generator's line jitter (not by RF noise), so it cannot rank them either. FM clicks (|dphi|>1.6 rad)
do separate [CORRECTED 12-09: this metric counts sync-tip deviation peaks, not clicks; true clicks ANT2 3.4, all combiners 0.5-0.7; see research/combine/mrc-fix-1209.md (private working log)]: ANT2 16/window, ANT3 184, EGC 65, MRC 124 -> adding the 11 dB weaker ANT3 chain ADDS clicks here
(my MRC weights from envelope variance are crude). Selection (rms, M7 pre-score, oracle) always picks ANT2 = no loss.
Phase alignment is easy: 0x0c chains |rho| 0.93-0.96, phase 5-12 deg, drift < 2 deg within a window (sim/combine/look.py).
VERDICT: NOT PROVEN that any combining beats the best single antenna; this capture cannot show it (signal too strong,
ANT3 11 dB below ANT2). No method won -> per the brief, fix27c was NOT built.

## Why 0x03 gives zero pictures (from the samples; strong evidence)
1. Mask 0x03 data is at 30.72 MS/s, not 15.36: line period 1950-1952 pairs (autocorr, 0x0c: 976), FM sync depth half
   (-0.7 vs -1.35 rad per sample). The daemon assumes 15.36 -> sees lines twice as long -> counts about half the
   h-syncs: matches live "hsync stuck at 51-53, never 100" (notes/ant4-auto2-1208.md). Decimating ANT0 x2 gives
   89 % hsync, 12/14 picture windows (table). Also a 16 ms capture then covers only 8 ms.
2. The ANT1 chain (word1 in 0x03) has a dead Q: Q std 274 vs I 1367, Q DC +-1300, I/Q not in quadrature; its FM demod
   is not video (0 % hsync even decimated). ANT0 is also IQ-skewed (I/Q corr 0.47-0.86) but demodulates.
   The hook picks the slot by rms (I energy alone keeps ANT1's rms high), so live it chose ANT1 454/467 windows.
   (Single 0x02 = ANT1 still gives 4.3 pic/s live; whether ANT1 also runs 2x rate / dead Q alone is UNKNOWN.)
Fix for 0x03 if ever wanted: hook decimates x2 (2-tap avg + skip) when mask has bits 0/1, and never selects a chain
whose Q/I std ratio < 0.5. Not built.

## Research step: NOT DONE (budget). research/combine/INDEX.md (private working log) not written.

## NEXT STEPS
1. Live capture spec (goggles free): daemon stopped, fresh s2_ap_bringup, bw 4, tune 095e; mask 0x0c ONLY, raw
   `s2_usb3_ctl iq F 0x1e0000 0x00103100 c ffff` (full 16 ms, 245760 pairs) x 60 per level, at ESP bars gain 17 and at
   WEAK levels (gain 0..6 or TX attenuated / turned away so ANT2 alone is at ~4 pic/s), ideally antennas pointed apart so
   chains fade independently. Same for 0x04 and 0x08 single (do they also come out at 15.36?), and 0x02 single (ANT1
   dead Q?). Re-run: python3 sim/combine/run_table.py with D pointed at the new folder (2 ms -> 16 ms windows, hsync
   no longer saturates; picture = >=160 hsync per window, as score_live.py).
2. If EGC/MRC/selection win on weak data: put the choice on the M7 (pre-score 4096 pairs per slot, or EGC with
   phase from the 1024-pair rms pass: one complex rotate+add per pair, 2 reads), daemon change minimal; copy fix26 -> fix27c.
3. Research INDEX (selection / EGC / MRC for FM video, FPV diversity receivers e.g. open RX5808 diversity firmware
   (rssi selection), expired video-diversity patents) still to do.

Reused / Adapted / New
- Reused: fm_cvbs_demod_fix9.c (daemon demod), hook_ant4/s2_fm_disc.h discriminator, saved ant01 raw captures.
- Adapted: onradio_hosttest.c -> sim/combine/hs_score.c (windows in sequence, combined IQ input).
- New: sim/combine/look.py (chain stats), cmb.py (EGC/MRC/selection/metrics), run_table.py (table).

Files made
- sim/combine/look.py - per-window rms, |rho|, phase, envelope per chain - kept
- sim/combine/cmb.py - combining methods + metrics; aligned_snr() - didn't work (sync edge finder flaky on ESP signal, gave -20 dB on good windows; not used in table)
- sim/combine/hs_score.c - host decode of combined IQ through hook disc + daemon demod - kept (binary in scratch/combine/hs_score)
- sim/combine/run_table.py - offline table - kept; sim/combine/table_ant01.md - its output
- sim/combine/table.py - first table with 1-line SNR only - superseded by run_table.py
