Copied from the working log on 2026-12-09.

# M7 demod speed (2026-12-09, helper): where the 35.5 ms goes, and a faster bit-identical core
Context: owner's own goggles + own ESP32 colour-bar transmitter; receive-only. The add-on runs on the radio-side M7 and does the FM demod; nothing leaves the machines. Undo: `tools/swap_daemon.sh --std fix32` (settlegap default; or `AMASK=0x04 tools/swap_daemon.sh --std fix32`).

## Where the time goes (measured live, DWT cycle counters in the hook trailer, base = settlegap blob, fix32)
- m7_demod_cyc_avg 18.5 M cycles/window + m7_usb_cyc_avg 3.7 M = 22.2 M = 35.5 ms at ~625 MHz: the demod IS the whole "M7 phase" (hdr->done p50 35.48 ms, baseline slice base0: 17.8 seq/s, 17.7 locked/s).
- 162,816 samples/window -> 114 cyc/sample. Probe bench (m7-probe, read-only) on the ring: LDM8 9.5 cyc/word (38.9 k cyc per 16 KB; LDR 50, LDRD 33, LDM4 18) -> ring reads are only ~19 cyc/sample (~3 M cyc). The rest (~90 cyc/sample, ~15 M cyc) is COMPUTE: a new compute-only bench (4096 real IQ samples held in ITCM, probe arg bit 2) gives 91-96 cyc/sample for the existing core. So the lever is instruction count, not memory.
- The -Os build leaves ~80 instructions/sample. A 4-way stage-interleaved atan (fmd2_atan4) spilled registers and gave 90 cyc/sample = no gain (BAD idea, kept in the header, not used live except for unaligned output).
- Same scalar code compiled at -O2: 77 cyc/sample (probe: 0x4cdeb = 314,859 cyc per 4096; -O3 = 78). That is -15..-20 % compute, same arithmetic.

## Offline exactness (done)
- sim/hook_m7pick_fa/fast2_hosttest.c: (a) fmd2_atan4 vs fmd_atan2_q6, 2e9 xorshift cases (log-uniform magnitudes, near-45-degree, tiny x/y, all signs): 0 mismatches; (b) fmd_run (reference, per-sample) vs fmd_run_fast2 (host gather) on real captures iq_run9/*.bin, both slots, odd ring lengths / skips / wraps / chunk edges / unaligned output: 0 mismatches = BYTE-IDENTICAL (row5 + row8: 403.7 M samples; all-files rerun in scratch/m7demod/base/ht3_all.txt). Live: bench r[52]=1 (outputs and state identical to old core on the target).
- ARM code itself checked only by the on-target bench equality (no emulator).

## Live results
| | base0 (settlegap, old core) | fa (scalar -O2 core) |
|---|---|---|
| m7_demod_cyc_avg | 18.53 M (114 cyc/sample) | 16.76 M (103 cyc/sample), -9.6 % |
| hdr->done p50 | 35.48 ms | 32.64 ms (-2.8 ms) |
| seq/s mean (17 x 10 s) | 17.8 (min 16.5) | 18.6 (min 17.5) |
| locked/s mean | 17.7 | 18.5 |
Slices: despike/base0.* and despike/fa3.* (slice.sh, 3 min each, same ESP, gain 17, mask 0x04, fix32 + despike ON + L1C2 write). Gain +0.8 fields/s (+4.5 %), less than the bench promised (-15 % compute): live per-sample cost includes ~19 cyc ring read + store + loop. Stalls: see soak line below.

## How it is switched
HOOK_VARIANT=fa -> bin/s2_ap_hook_g3.m7pick-fa.bin (private working log) (built from sim/hook_m7pick_fa/hook_m7pick_fa.c with -DM7_FA; without -DM7_FA same file keeps the old call). Old path: HOOK_VARIANT=settlegap (default, unchanged). NOTE for the lead: the brief says the swap default is fix32, but `tools/swap_daemon.sh` with NO arguments installs fix14 (old standard); use `--std fix32` (the first swap here did that by mistake for ~3 min, fixed).
Build: `arm-none-eabi-gcc -mcpu=cortex-m7 -mthumb -Os -ffreestanding -fno-builtin -nostdlib -Wall -Wextra -DTARGET_G3_1400 -DM7_FA -T s2_ap_hook.ld hook_m7pick_fa.c -o fa.elf` (the settlegap patch is already applied in this source; it reproduced sha 072579f0 before my edits).

## NEXT (not done)
- Hand-tuned scalar atan (target ~65 instr/sample vs 77 now) or a threshold table in the 8 KB of free ITCM; mca-style count says ~-10 cyc/sample more.
- Cache the ring (MPU change, risky) would only cut the ~3 M cycle read part.

Reused/Adapted/New: Reused fmd_run/fmd_run_fast/hosttest, probe command, slice.sh/wintime_report.py; Adapted hosttest -> fast2_hosttest; New s2_fm_disc_fast2.h (4-way core, O2 scalar core), compute bench in m7-probe.

Soak: one bring-up, uptime 651 s (>10 min), frames 12079 (mean 18.5/s), last 20 s 18.7 seq/s, no stall, no full swap. State left LIVE = fix32 + hook fa. (m7_usb_cyc_avg later read 12 M: it includes the probe/bench windows' wait; not investigated.)
