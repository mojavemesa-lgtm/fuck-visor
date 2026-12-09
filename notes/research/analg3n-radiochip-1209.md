Copied from the working log on 2026-12-09.

# AnalG3N sdr/s2_ap_hook.c vs upstream OpenDJI vs ours (m7pick2) - 2026-12-09

Files: theirs (other repo checkout) (2359 lines, HEAD d624f1d; the +1569 is c739df3 with earlier
eac6a4e, f5d5f09). Upstream LAP87__OpenDJI/sdr/s2_ap_hook.c (1018). Ours sim/hook_m7pick2/hook_m7pick2.c (1370; m7pick source;
m7pick itself is sim/hook_m7pick/hook_m7pick.c). Read-only; nothing built or run.
Coverage: READ IN FULL = lines 140-235, 255-660 (gain, continuous-RX, tune, bw), 1273-1690 (run_iq_field_fm), 1915-1932,
2052-2092, 2285-2315, FM-loop headers 729-736/857-866. SKIMMED = run_iq_stream_i8 (949-1272), run_iq_stream_raw (1692-1914),
run_iq_capture (1959-2050), CMD_SCAN_CH (2212-2276), the asm body of m7_fm_loop4_asm (737-820), decim2 packer body.
One brief mismatch: none. (Note: our hook is built -DTARGET_G3_1400 too, hook_m7pick2.c:6.)

## Big picture
Ours = SNAPSHOT: arm DMA, wait, freeze, then demod the frozen 16-bit ring on the M7 and send synchronously chunk by chunk
(hook_m7pick2.c:711-812, run_iq_capture:620). Theirs = STREAM: one command (CMD_IQ_FIELD_FM=15) runs a continuous ring
reader that demods while the DMA keeps writing and a second RTOS task sends USB in parallel. Same wire idea (int8 FM
discriminator out, 1 byte/sample), same ring (0x731d8000), same dump-engine registers (base+0x20..0x38, 0x24=0x00103100).

## Change list
| # | Change | Where (theirs) | Status |
|---|--------|----------------|--------|
| 1 | Async USB TX task + 32 x 8 KiB TX ring (g_tx_wr/g_tx_rd), coalesces up to 4 full slots (32 KiB) per DWC3 write; M7 demod overlaps USB DMA. Header sent first with zero wait. | :157-159, :189-226, :1634-1680 | NEW-to-us. Ours sends synchronously after each demod chunk (hook_m7pick2.c:776,801,810; our own cycle counters cyc_demod/cyc_usb :790-806 time exactly this). Upstream: no. |
| 2 | Keep-DMA-warm (flags bit3): do not stop/re-arm the RXDFE dump engine between fields; resume from saved read offset, prev sample, DC state (g_warm_*) so no samples are lost; if host paused >5 ms snap to the live edge. | :1300-1360, :150-190 (stop_warm_dma_if_active) | NEW-to-us. Ours re-arms every capture (run_iq_capture :620ff, freeze :582-610). Upstream: no. |
| 3 | Continuous drain of a circular ring while capturing (drop detection via DMA write pointer base+0x5c, overruns counter, max_avail, stall guard 100000), ring 0x140000 B (1.25 MiB) | :1380-1560 | NEW-to-us (ours freezes then reads the frozen buffer). |
| 4 | Full-field length: up to 327680 B per field (FM_FIELD_MAX_BYTES, 21.3 ms @15.36 MSPS), async mode up to 8 MiB multi-field epochs | :150, :1289-1298 | NEW (ours caps at IQ_DUMP_MAX 0x1e8000 snapshot; our default 0x1e0000 :719 = 16 ms of 4-slot ring) |
| 5 | Sample format: input 16-bit I/Q 8 B/sample, output int8 FM discriminator. Hand-scheduled Thumb-2 loop (m7_fm_loop4_asm :732) using a 4 KiB 6x6-bit atan2 LUT (atan2_6x6_itcm.h) vs ours fmd_atan2_q6 polynomial + LDM-burst gather (s2_fm_disc_fast.h:1-25). Chunk-rate complex DC + envelope tracker (fm_update_dc_pack :823). | :729-866 | Same goal both; different implementation. Ours also-in-ours as fmd_run_fast (hook_m7pick2.c:741). Their LUT/asm NEW as technique (SKIMMED body). Output bytes per sample identical (1 B). |
| 6 | 7.68 MSPS FAST B/W: 4-tap [1,1,1,1]/4 anti-alias 2:1 decimate (flags bit1) | :867-904 | NEW-to-us (we always use 15.36). |
| 7 | Raw int8 I/Q packer (no FM math) and run_iq_stream_i8 with auto-shift, decim 0..4, endless stream | :905-1272 | Upstream has CMD_IQ_STREAM_I8/RAW (upstream-already, #12/#13); their packer/auto-shift is extra, SKIMMED. |
| 8 | wait_g3_rx_active(550): poll L1C rx_state byte (0x71248f4c bits23:16 ==2) and dwell word (0x71248f48) before arming | :535-547, :1303 | NEW-to-us as such. We have the older gate idea (v2 a3 bit31 sync gate, hook_m7pick2.c:12-15 comment) and our own dead-phase work; they never read 0x71248f4c. |
| 9 | CONTINUOUS-RX PATCH (g3_set_continuous_rx): writes 6 words in L1C2 code in SHARERAM (0x7302a710, a798, a79c, a860, a890, a87c) to force rx_state=2 (live RX) and (hold_slot=1) never leave the locked channel slot; restore writes the stock words. Applied in tune_5g_sync; claims to remove the 320/480 ms idle-mute and the 5 ms re-sync glitch. | :484-533, :602-657 | NEW-to-us and NEW vs upstream (no such code upstream; no 0x7302a in our notes/research/sim (private working log)). |
| 10 | Direct RFIC gain control via SPI (CH0 0x52008800, CH1 0x52009000, regs 0x21/0x25/0x29/0x2d) plus patching the 54 pre-compiled L1C SPI templates in DTCM 0x7125d000-0x7126c800, the SHARERAM 17-word r25 gain LUT (0x73002e34, via ptr 0x7126c0e0) and the live gain shadow words 0x7126c17c/0x7126c180; 12-entry table g_g3_gain_*, 0xff restores. New command CMD_SET_RX_GAIN=16. | :262-480 | NEW-to-us. Ours: gain only via the link-ctx bytes / gain-table hold at 0x712161a4 (notes/gainhold-1600.md (private working log):24-35, TRIED.md:32), never RFIC SPI or LUT. Upstream: no. |
| 11 | tune_5g_sync: skips retune if already on nf/bw, 35 ms settle after CUR_NF changes, re-applies custom gain after tune | :602-657 | Mostly NEW (upstream tune had no settle/gain re-apply; ours same as upstream, hook_m7pick2.c:1239). |
| 12 | set_bw_code: guards bw to {4,5} on G3 (bw=3 halts L1C), stops warm DMA first; restore_digital_stock | :550-600 | Guard also-in-ours (v2 comment hook_m7pick2.c:~10, same finding); rest upstream-already. |
| 13 | MPU R12 map of 0x73000000-0x733fffff Normal Non-Cacheable (INCR8 burst via LDMIA) | :228-236 | upstream-already; also-in-ours (we measured LDR vs LDM, s2_fm_disc_fast.h:5-9). |
| 14 | HOOK_RAM 256K -> 512K in linker script (needed for 256 KiB TX ring + 320 KiB field) | s2_ap_hook.ld | NEW-to-us (ours 256K, sim/hook_m7pick2/s2_ap_hook.ld:12). Check the region 0x61180000+512K is really free before use (unverified). |
| 15 | Header status word packs mean_abs<<16 | loop_ms<<24 | drain_ms<<16 | max_avail | overruns (timing telemetry). | :1620-1650 | Similar idea in ours (info words, FMD trailer cyc counters :808); theirs NEW detail: ring headroom (max_avail) + drain time. |
| 16 | Commands: 15 = IQ_FIELD_FM (reuses upstream's id 15 = IQ_DEMOD_S8), 16 = SET_RX_GAIN. | :97-98 | NEW. WARNING id clash: ours uses 16 = FM_DEMOD (hook_m7pick2.c:94), 18, 19, 20 for fast/probe/pair. Port with other ids. |
| 17 | CMD_SCAN_CH returns per-antenna AC rms/peak after DC removal (rms2/rms3 x100) | :2212-2276 | upstream has SCAN_CH; extra rms is SKIMMED, we already have rms in our info words. |

## Rank of NEW-to-us items by likely payoff for our open problems
(problems: stalls/freezes = DMA engine block, ~24-33% dead third in ~507 ms cycle, frame rate, gain control)
1. #9 continuous-RX patch. The only item aimed at the dead third. Our measurements: dead phase is the 0xec phase, a free-running
   ~507 ms cycle, likely stock idle drone-search loop (notes/radio-gate.md:84-86, deadphase-1208.md:7). Their patch claims to
   kill the 320/480 ms idle mute by forcing rx_state=2 and holding the slot. Cheap to test: 6 words, restorable.
   CAVEAT: addresses are L1C2 code in SHARERAM for fw 1400; we have not read the L1C2 code (firmware-image analysis omitted from the public notes). FIRST read the 6 words and compare to the stock values in :515-520
   (0x7302a710 should read 0x1a12ea4f etc.). If they do not match, stop. Not proven to affect our 0xec gain phase (that is a
   gain-table step, may be a different mechanism than rx_state).
2. #2 + #3 keep-warm DMA and continuous ring drain. Our stall is a DMA-engine block (research/stall-dmablock-1208.md (private working log));
   we stop/re-arm the engine each capture, they do it once and never stop it between fields. Plausibly removes the re-arm
   trigger and the per-cycle arm/freeze gap. Larger rewrite of our capture command (new code ~150 lines, host-testable parts
   already ours). Their own comment claims 0 ms gap, 45-50 FPS (unmeasured claim, from their source comment only).
3. #1 async USB TX ring. We spend time sending serially after the demod (our cyc_usb counter). Overlap lifts frame rate; needs
   HOOK_RAM 512K (#14) or a smaller ring. Depends on #2 to matter.
4. #10 RFIC SPI gain + LUT + template patch. Real gain control with 12 steps, claimed zero reverts. Our gain hold is on a different
   table (0x712161a4) and our dead phase shows gain byte3 0xec; their LUT holds r25 on the 5.8 GHz RX LUT, which may also
   hold the levels. Risk: SPI writes to the RFIC from the M7 while L1C is also writing; scanning 0x7125d000-0x7126c7c0 by pattern.
   Test read-only first (scan templates count, LUT == 0x16,0x15,0x14 at 0x73002e34).
5. #8 wait_g3_rx_active + #11 retune settle. Small, safe polishing.
6. #6 7.68 MSPS decimate: would halve USB bandwidth for B/W; low value for our colour-first goal.
7. #5 LUT atan2 asm: only if M7 compute (not bus) is our limit; our notes (m7-speed-1208.md) put the cost in bus reads (non-cacheable ring), which we already attack with LDM bursts.

## Open-source note
All MIT. Pieces worth borrowing (keep credit): TX ring task :157-226 and warm-DMA logic :1300-1360 (commit c739df3/f5d5f09);
continuous-RX words :484-533; RFIC SPI :262-480 (commit eac6a4e). Not borrowing blindly: their code assumes one-shot field
commands from their daemon.

## Reused/Adapted/New
Reused: our existing notes (radio-gate, deadphase, gainhold-1600, TRIED) and the earlier diff list for context. New: this report only.
## Files made
(private working folder) - this report - kept
(private working folder) - raw git diff -U0 of their hook vs fork point - kept (scratch)
