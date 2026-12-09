Copied from the working log on 2026-12-09.

# deadphase-1208: what changes in the radio in the dead (gain byte3 = 0xec) phase vs the live (0x2b) phase
Verdict (proven, 2 live bring-ups, read-only): the TUNED CHANNEL, SCAN SLOTS, ANTENNA/CHAIN words and the rest of the gain record do NOT change with the phase (constant in all ~1600 windows). Only the gain byte labels the phase. What does change in lockstep is the RX-DFE input-power accumulators (MMIO 0x52041018, 0x5204101c): ~4 orders lower in 0xec, i.e. the front end hears nothing in that phase. The hypothesis "radio hops channel / switches antenna in that phase" is NOT supported by any word we can read; cause of the silence stays below DTCM (analog front end / gating), as in notes/radio-gate.md.

## Method
fix22 (sim/s2_sdr_daemon_fix22.c, build22.sh, fix22_hosttest.sh PASS) = fix19 + per capture, bundled behind the capture request like the fix19 gain word, 4 CMD_R32 reads (read-only, replies in order, same row/clock in wintime.csv, columns x0..x40):
A 0x712161a4 x16 (gain record 0), B 0x71248f7c x1 (RF_CUR_NF), C 0x71286ab0 x8 (scan slots), D 0x712861ac x16 (chain/antenna block). Variant fix22m (-DXMMIO, build22m.sh): C = 0x52041000 x8, D = 0x52040000 x16 (RXDFE MMIO).
Each run: one bring-up, std settings (set-gate 0, antenna 1), bars on, dump-wintime at ~35 s, whole job ~75 s after bring-up. Data research/deadphase/wt_fix22.csv (private working log) (815 windows) and wt_fix22m.csv (770); analysis research/deadphase/an.py. (private working log)
Phase split by gain_b3: run 1: 0xec 432, 0x2b 229, 0x0a 154. Empty (nA==0) share: 0xec 90%, 0x2b 7%, 0x0a 6% (run 2: 88% / 6% / 5%). So the dead windows are the 0xec phase.

## Per-word result (A..D = blocks above)
| word(s) | behaviour | lockstep with 0xec? |
| 0x71248f7c (tuned NF, 0x0004095e), scan slots 0x71286ab0..cc (0x4095e, 0x095e0001, ...), chain block 0x712861ac.. (0x80007/0x60005, 0x21a021a...) | constant in every window of all phases | NO (no hop, no retune, no antenna switch visible) |
| gain record A1..A4, A6, A10..A13, A15 (A2 0x04010400, A11 0x0004095e, A13 0x800) | constant | NO |
| A0 and A14 (same word twice) | 0xec2b0100 / 0x2b2b0100 / 0x0a2b0100: only byte 3 changes, rest identical | this IS the phase label |
| A5 (0x22001xxx), A7, A8, A9 | free-running counters / noise; mean, spread and range equal in 0xec, 0x2b, 0x0a (A5 mean 570429464 vs 570429405, std ~2.3k both) | NO |
| MMIO 0x52041000/04/08/0c, 0x52040000.. (D0-D15) | constant (0xc4680000, 0xff, 0xd1d1d1d1 ...) | NO |
| MMIO 0x52041010, 0x52041014 | fluctuate, medians overlap between phases | weak/no |
| MMIO 0x52041018 (RX power acc.) | median 0xec 307 (10-90%: 38..1383); 0x2b 2434662 (2.1M..2.6M); 0x0a 2503 | YES: ~8000x lower in dead phase |
| MMIO 0x5204101c | median 0xec 73 (58..531); 0x2b 2465401; 0x0a 2624 | YES: ~34000x lower |
Reading: 0x2b = full signal, 0x0a = ~30 dB weaker (the weak third), 0xec = floor. Low 0x5204101c (<=0x100) in 58% of 0xec windows, 1% of 0x2b; P(empty | low) 0.87 vs 0.31 otherwise. These are effects (no input power), not causes.

## What this rules out / leaves
Ruled out as the lockstep switch (readable ones): tuned channel word, scan slots, antenna/chain block, gain-record fields, RXDFE config words. Not readable/not tried: PLL/LO lock and RFIC registers (not found as mapped words), an LO moved by a small step within the same channel word (would not show in NF word), RF mute/LNA bypass in the front end. Next: a wideband capture (bw 4) in the 0xec phase with a CW carrier on, to see if the carrier moved off-centre vs muted (research/dead-third-antenna-hop.md (private working log) idea 3); needs a hook/daemon change, not done.
Caveats: the reads sit behind the capture reply, so they show the state at capture end; 0xec phase rows are 58% of windows in these runs (radio==1 mix), more than the 33% in older notes.

## State / undo
End state: fix19 standard (swap_daemon.sh --std fix19, sha bdc00d7d...), ESP untouched (bars on), stall logger restarted (FIXV=fix19). No radio writes. Nothing backed up/changed besides new files; fix22 binaries are in bin/ (delete to revert); analog.cmd rotated by swap as usual.

Reused/Adapted/New: Reused fix19 per-capture gain peek + wintime csv (extended to 4 reads), swap_daemon.sh, fix19 hosttest. Adapted: fix19 -> fix22 (+fix22m MMIO build flag), alignment idea from gainhold-live. New: an.py.
Files made: sim/s2_sdr_daemon_fix22.c, build22.sh, build22m.sh, fix22_hosttest.c/.sh - kept; bin/s2_sdr_daemon.fix22, (private working log) .fix22m - kept (not production); research/deadphase/{an.py,wt_fix22.csv,wt_fix22m.csv} (private working log) - kept; this note.
