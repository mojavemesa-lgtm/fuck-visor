# m7-speed-1208: make the M7 add-on (CMD_FM_DEMOD) faster - 2026-12-08. STATUS: WORKS LIVE after a daemon fix (see "Cause found"); mode 2 = ~21 % less header->end; NOT the standard (fix26 was the standard then)

> **Update 2026-12-09:** Historical log of 2026-12-08. The fix28 / m7fast faster add-on later FAILED live; Current standard: fix32 + settle-gap add-on + L1C2 mute-lock, antenna mask 0x04 (start line `tools/swap_daemon.sh --std fix32`, see README.md). Do not follow the "end on fix26 / fix28" lines below.

## Facts gathered (sources)
- Hook source in use (fix25/26/27 = ant4 blob): sim/hook_ant4/hook_ant4.c (+ s2_fm_disc.h, s2_addr_guard.h, s2_ap_hook.ld).
  Build line (notes/ant4-auto-1208.md:13): `arm-none-eabi-gcc -mcpu=cortex-m7 -mthumb -Os -ffreestanding -fno-builtin -nostdlib
  -Wall -Wextra -DTARGET_G3_1400 -T s2_ap_hook.ld X.c -o X.elf; arm-none-eabi-objcopy -O binary X.elf X.bin`.
  Deployed blob: a disk with free space/g3/port1600/OpenDJI/sdr/s2_ap_hook_g3.ant4.bin; bringup picks it with ODJI_HOOK=ant4
  (s2_ap_bringup.py:566-571); tools/swap_daemon.sh:15 sets ODJI_HOOK=ant4 for fix25*|fix26*|fix27*.
- Commands taken: 1-14, 16 (FM_DEMOD), 17 (gainhold, other branch). Free: 18, 19.
- Ring: IQ_DUMP_DST 0x731d8000 (SHARERAM), mapped by hook MPU R12 RBAR 0x73000000 RASR 0x1308002b = 4 MB, TEX=001 C=0 B=0
  = Normal NON-cacheable, XN, full access. .bss (g_stream_buf 64 KB) at 0x61180000 (stock MPU R4, attributes UNKNOWN).
  Task stack 0x1000 (4 KB) -> no big stack buffers.
- Single-antenna masks (0x04/0x08): 1 sample per 8-B pair (one populated word; hook picks slot by rms).
  npairs 245760 per 0x1e0000, skip 82944 -> 162816 samples demodulated/sent per data window.
- fmd_run (s2_fm_disc.h:46-70): per sample 1 uncached LDR (volatile) + DC sub + cross/dot + fmd_atan2_q6 (1 UDIV) + 1 STRB.
- The stock AP firmware was not read (firmware-image analysis omitted from the public notes) -> whether stock enables
  the D-cache (CCR.DC), which MPU regions are free, and the M7 clock are UNKNOWN offline -> need a live probe (cmd 19).
- Timing split ARGUED from existing numbers: header->end 45.6 ms / 162816 samples = 280 ns/sample; USB 163 KB at ~27 MB/s
  (findings rxdfe-and-iq-streaming.md (private working log):5) ~ 6 ms (37 ns/sample) -> ~243 ns/sample read+compute. CMD_IQ_STREAM_I8 decim=1
  (same 1 uncached LDR per sample + 2 byte stores, 8.23 MB/s incl. USB) -> ~169 ns/sample read+convert. So read ~150-165 ns,
  compute ~75-90 ns per sample (ARGUED, not measured).

## Design (being built as fix28 + m7fast hook)
Hook sim/hook_m7fast/hook_m7fast.c = copy of hook_ant4.c + two NEW commands; cmd 16 and all others unchanged.
1. CMD_FM_DEMOD_FAST = 18: same request args as 16, except a2 = skip_pairs (low 24 bits) | read_mode << 24.
   read_mode 0 = per-sample LDR (as 16), 1 = LDM 4 words (2 pairs per instruction), 2 = LDM 8 words (4 pairs per instr).
   Arithmetic byte-identical to fmd_run (same fmd_atan2_q6, same DC, same seam/have_prev rules); output packed 4 int8 per
   32-bit store. Reply = SAME layout as 16 (16-B info + seg A + seg B) PLUS a 16-B trailer at the END:
   {magic 0x4d374658 'XF7M', mode_used, cyc_demod (DWT CYCCNT, compute+reads, excl. USB), cyc_usb}. hdr.len includes it.
2. CMD_M7_PROBE = 19 (read-only except DWT enable + CSSELR select): returns CCR, CLIDR, CCSIDR(L1D), MPU_TYPE, MPU_CTRL,
   RBAR/RASR of regions 0..15 (RNR saved/restored, IRQs masked around), DEMCR, DWT_CTRL, CYCCNT over VTASK_DELAY(10)
   (-> M7 MHz), and cycles for 4096 reads from the ring with LDR / LDRD / LDM4 / LDM8, plus LDR from .bss and from stack.
   Optional (a0 bit0) cached bench ONLY if CCR.DC=1 and an MPU region >12 is disabled: temporary region over
   0x73200000 (64 KB, fully inside the ring), Write-Through, invalidate by address before+after, region disabled after.
Daemon fix28 = fix26 + `set-m7 off|0|1|2` (default 2): radio path sends cmd 18 instead of 16; main thread checks + strips the
16-B trailer (rsp.len -= 16) before the worker sees it, so process_radio_frame is unchanged; analog.status gains
m7_mode, m7_demod_cyc_avg, m7_usb_cyc_avg, m7_fast_n. cmd 18 error/timeout or bad trailer -> loud fallback to cmd 16
(stderr + analog.status m7=off-FALLBACK), never silent.
Cached demod (whole ring) NOT built: needs probe answers (DC on? free regions?) and r0p1 Write-Through erratum check.

## Research finds (2026-12-08; files research/m7-speed/web-memsys.md, (private working log) web-atan.md)
- Arm Cortex-M7 TRM DDI 0489F (read in full, the chapter text; r1p2-era manual, so r0p1 differences are unchecked): non-cacheable Normal loads
  are "INCR N (N:1-4) 64-bit read transfers, for individual loads and load multiples". So one LDM inside a 32-B line = ONE burst.
  Bursts split at 32-B boundaries. No data-side prefetch. 32-B line fill = 4-beat wrap burst.
- NXP memory benchmark (read in full, tables): RT1050 uncached single LDR 120 MB/s vs LDM8 531 MB/s (= cached 530 MB/s);
  RT1176 96 vs 591 MB/s. -> the per-request cost dominates; LDM8 gets about 4.4-6x (MEASURED by NXP on their chips, ARGUED for ours).
  Our ~150 ns/read is 3-5x worse than NXP's per-LDR cost, so the interconnect is slower, but the lever is the same: fewer requests.
- Cache option RASR values for the 4 MB region (computed, cross-checked against mpu_armv7.h): WT 0x1302002b, WB no-WA 0x1303002b,
  WB WA 0x130B002b; keep S=0. DCIMVAC cost per line NOT FOUND (only a snippet: ~9 cycles/line on STM32F769).
- atan2 (web-atan.md): no cheaper exact drop-in; CMSIS arm_atan2_q15 still divides. Reciprocal table + Newton = own untested idea.
  SMUAD/SMUSDX would compute cross/dot in 2 instructions but are NOT bit-identical (the >>1 floors per product) -> rejected for
  this "matches" build; a later option if one accepts +/-1-count differences. M7 UDIV 2-12 cycles (snippet).
- Borrowable code: CMSIS core_cm7.h (Apache-2.0) cache-by-address functions; rtl_fm/GNU Radio = GPL, ideas only.

## Daemon fix28 (built 2026-12-08; commit 6c51147 + follow-up)
- sim/s2_sdr_daemon_fix28.c = fix26 + (a) `set-m7 off|0|1|2` (default 2); (b) radio requests via fm_cmd()/fm_a2(): cmd 18 with
  a2 = skip | mode<<24, or exactly fix26's cmd 16 when off; used at BOTH the direct send and the pre-send, so the pre-send compare
  still matches; (c) trailer check+strip in s2_recv_inner (m7_strip_trailer), the one place every reply passes (direct, pre-send,
  drain_keep, stale discard), so worker/wintime/phase/process_radio_frame see the exact cmd-16 payload; (d) cmd-18 error/timeout or
  bad trailer (status/short/magic; an old hook answers len 0 -> "short") -> m7 off + stderr "fix28: CMD_FM_DEMOD_FAST failed (...),
  falling back to cmd 16"; a further cmd-16 failure then takes fix9's existing raw fallback; (e) analog.status line
  `m7=<0|1|2|off|off-FALLBACK> m7_fast_n= m7_demod_cyc_avg= m7_usb_cyc_avg= m7_mode_used=0x...` (+ m7_fallback_reason=);
  (f) analog.cmd `m7-probe [A0hex]` sends cmd 19 and appends "m7probe IDX 0xVALUE" lines to peek.txt (A0 bit0 = cached bench, risky).
- CMD_FM_DEMOD sites in fix26 and what fix28 does: :126 define (kept, +18 define); :510 wintime rec filter (+cmd 18);
  :2641 direct send (fm_cmd/fm_a2); :2647 pre-send compare (unchanged, compares the same fm_cmd words); :2664 failure (cmd-18 branch
  first, then fix9's); :2687 pre-send (fm_cmd/fm_a2); :2697 bad-reply (unchanged: payload is already cmd-16 shaped); :1613
  process_radio_frame (unchanged).
- Checks (MEASURED, host): fix26 rebuilt from source with build26.sh into scratch = byte-identical to bin/s2_sdr_daemon.fix26 (private working log)
  (6d465bed...). sim/fix28_hosttest.sh compiles the daemon's own m7 block: strip of a cmd-18 reply = cmd-16 bytes and length
  (synthetic 162832 B and real ant01/ac/0.3.bin), bad magic/short/len 0/status!=0 -> refused with the right reason, request words
  for m7 2/0/off (off = fix26's exact words): PASS. NOT covered offline: the main-loop fallback branch, set-m7/m7-probe parsing,
  analog.status text, USB timing (need the goggles). Decode equivalence follows from byte-identical payloads (ARGUED).
- tools/swap_daemon.sh: `fix28*) ODJI_HOOK=m7fast` (atomic replace; backup tools/swap_daemon.sh.bak-20261208-m7fast).

## Hook m7fast (built 2026-12-08, commit 78f4f78)
- sim/hook_m7fast/ (copy of hook_ant4 + cmd 18 FM_DEMOD_FAST + cmd 19 M7_PROBE; new s2_fm_disc_fast.h). Blob
  bin/s2_ap_hook_g3.m7fast.bin (private working log) 8999 B (sha256 85a755f2...), fits the 24 KB ITCM; copied to OpenDJI sdr/ and picked by
  ODJI_HOOK=m7fast in s2_ap_bringup.py:572.
- Host check (MEASURED): fmd_run vs fmd_run_fast, modes 1/2, on real captures (iq_run9 + ant01/ac), both slots, many
  skip/start/wrap offsets: 250880 cases, 26.2 G samples, 0 mismatches = BYTE-IDENTICAL (rerun independently on 3 ant01 files:
  5376 cases, 0 mismatches). The ARM build itself was not executed (no qemu); the LDM asm was checked in the disassembly only
  ((scratch folder, not in the repo)).
- Timing estimate (llvm-mca, MODEL, compute only, memory not modelled): old ~82 cycles/sample, mode 2 ~64 -> ~22 % less
  compute. The bigger expected win is memory: 1 LDM8 burst per 4 samples instead of 4 uncached LDRs. NXP measured 4.4-6x
  uncached bandwidth for LDM8 vs LDR on their M7 chips (ARGUED for ours). With read ~150-165 ns + compute ~75-90 ns per sample
  today, ARGUED best case mode 2 ~ 45.6 ms -> ~20-25 ms per window header->end; live speed-up NOT PROVEN.

## Reused / Adapted / New
- Reused: hook_ant4.c (all old commands), s2_fm_disc.h (fmd_atan2_q6, same arithmetic), s2_ap_hook.ld, s2_addr_guard.h, build
  recipes (ant4 rebuild byte-identical; fix26 rebuild byte-identical), fix26 daemon, peek.txt/analog.cmd plumbing, CMSIS core_cm7.h
  register/cache sequence (Apache-2.0, credited).
- Adapted: sim/onradio_hosttest.c -> sim/hook_m7fast/hosttest.c; build26.sh -> build28.sh; swap_daemon.sh (+fix28 line).
- New: s2_fm_disc_fast.h (LDM gather; nothing existing did burst reads), cmd 18/19 handlers, m7_strip_trailer + set-m7 +
  m7-probe in fix28, sim/fix28_hosttest.* (no existing test covered the trailer).
- Rejected this round: SMUAD/SMUSDX cross/dot (not bit-identical), earlier decimation (changes output), DMA into TCM (too small,
  engine unknown), cached whole-ring demod (wait for the probe: CCR.DC, free MPU region, r0p1 erratum).

## Live test plan (NOT run; needs the goggles free; each daemon run < 100 s uptime)
Build pair: daemon bin/s2_sdr_daemon.fix28 (private working log) + hook blob s2_ap_hook_g3.m7fast.bin (swap_daemon.sh picks it for fix28*).
Same session, same channel/antenna (ANT2 = mask 0x04), ESP bars on, compare against fix26 ANT2.
```
adb push bin/s2_sdr_daemon.fix28 (private working log) /data/local/tmp/s2_sdr_daemon.fix28
tools/swap_daemon.sh --std fix26           # baseline: 60-90 s, note analog.status demod_radio_frames + wintime rows
tools/swap_daemon.sh --std fix28           # m7fast hook; then in analog.cmd:
  m7-probe                                 # read-only; peek.txt gets "m7probe IDX 0x..." (CCR.DC, MPU, MHz, read bench)
  set-m7 0   (wait ~25 s)  set-m7 1  (~25 s)  set-m7 2  (~25 s)     # A/B within one < 100 s run, or one run per mode
tools/swap_daemon.sh --std fix26           # ALWAYS end on the standard
```
Compare per mode vs fix26: windows/s (demod_radio_frames delta / s), pictures/s (wintime pic rows or live_fps_now),
header->end ms (wintime), m7_demod_cyc_avg / M7 MHz (from the probe) = ms of M7 work per window. Success = mode 2 shows a
lower header->end and more windows/s with the same picture; m7=off-FALLBACK anywhere = hook problem, stop and read stderr.
Only AFTER the probe: `m7-probe 1` (cached bench) if CCR.DC=1 and a region 13-15 is free - risky (MPU/cache change).

## Risks and recovery
- The hook is RAM-only: a hang or fault in the new code stops the radio's USB answers until the goggles are power-cycled
  (likelihood low for cmd 18 modes 0-2: same reads as cmd 16 plus LDM of the same mapped region; medium for the cached bench).
  Recovery: power-cycle, re-enable adb with toolya (`toolya adb --yes --no-telemetry`),
  `tools/swap_daemon.sh --std fix26`. Nothing is written to flash.
- A wrong trailer or an old blob -> fix28 falls back loudly to cmd 16 (m7=off-FALLBACK), so a pairing mistake costs speed, not picture.

## Live result 12-08 (MEASURED; fix28 did NOT work live)
Runs: research/m7live (private working log)/ (run_m7.sh = fresh swap + optional set-m7 N + optional read-only m7-probe + 40 s segment; scored with research/ant4/live/score_live.py (private working log)).
Needed first: `adb push bin/s2_sdr_daemon.fix28 (private working log) /data/local/tmp/` (swap_daemon.sh --std fix28 fails with "cp: bad ..." otherwise).

| run | build / mode | start | windows/s | pictures/s | header->end ms (median) | M7 cycles |
|---|---|---|---|---|---|---|
| b1 | fix26 ANT2 baseline | GOOD (8.47 pic/s) | 22.2 | 8.47 | 44.7 | n/a (fix26 has no counter) |
| a0 | fix28 set-m7 0 (+ m7-probe) | n/a | 0 (no radio windows) | 0 | n/a | m7_demod_cyc_avg=0 |
| a1 | fix28 set-m7 1 | n/a | 0 | 0 | n/a | 0 |
| a2 | fix28 set-m7 2 | n/a | 0 | 0 | n/a | 0 |

- All three fix28 starts: bringup OK (hook blob m7fast loaded at 0x51000, PONG ok), then daemon stderr:
  `fix28: CMD_FM_DEMOD_FAST failed (status), falling back to cmd 16` and straight after
  `fix9: CMD_FM_DEMOD failed, falling back to raw I/Q`. analog.status: m7=off-FALLBACK m7_fallback_reason=status,
  demod=raw-FALLBACK demod_fallback_reason=cmd-error-or-timeout, demod_radio_frames=0, uptime_s frozen at 6.
- m7-probe (read-only) answer: `m7probe FAILED status=0xffffffff` -> no probe words obtained.
- So BOTH cmd 18/19 and the old cmd 16 fail on the m7fast blob while the same cmd 16 works on the ant4 blob (fix26).
  The first 32 bytes of m7fast and ant4 blobs are identical, and hook_m7fast.c lines 1-740 differ from hook_ant4.c only by
  the added #include (and one closing brace). Cause NOT found; suspects: the grown blob (8999 B vs 5383 B: .bss/.data
  placement or ITCM copy size "copy 0x3000"), a fault in the added code at init, or dispatcher change. Needs a look at the
  linker map / hook init before another live try. No power-cycle was needed; adb stayed up.
- Not a "bad start" effect: 3 of 3 failed identically, with demod_radio_frames=0 (a bad start still gives ~4 pic/s).
- Retry rule: stopped after 3 identical failures. Only the fix26 baseline is a valid number set.
- Side note: after the first return to fix26 one start showed demod_radio_frames stuck at 283 (stalled start); a second
  fix26 start gave ~22 windows/s. End state: fix26 ANT2 running, windows flowing.

## Cause found + fixed 12-08 (MEASURED) - it was the DAEMON, not the hook blob
- Cause: fix28's m7_strip_trailer() refused any cmd-18 reply with `status != 0`. But the reply status is NOT an error code: it is
  the capture status word (ring write pointer | bit0 = wrapped), e.g. 0x731d8001; every cmd-16 reply in fix26 carries it too
  (b1/c0 wt.csv status column = 1931343585.. = 0x731d81e1.., never 0) and fix26 never checks it. So EVERY cmd-18 reply was
  rejected ("fix28: CMD_FM_DEMOD_FAST failed (status)"). The hook was answering correctly all along.
- The 0xffffffff on cmd 16 / cmd 19 in a0-a2 is the daemon's own "no valid reply" code (rr != 0 -> 0xffffffff,
  s2_sdr_daemon_fix28.c m7probe/w32 lines), not a hook status. After the rejected cmd-18 reply the fallback path itself broke:
  cmd 16 failed, raw fallback, main loop froze (uptime_s 6). OPEN, not traced: the fallback branch (likely the stale pre-sent
  cmd-18 discard -> s2_recv -1 -> close/reopen). It no longer triggers, but a real cmd-18 failure would hit it again.
- Blob-size suspects ruled out: bringup copies (size+0xfff)&~0xfff = 0x3000 B (whole blob); the blob's own strings at
  0x53254 ("usb0bulk10") are used by the task to find USB, and PONG works, so 0x53000+ is intact; .bss unchanged at 0x61180000
  (69648 B); the address guard has no rodata.
- Fix: s2_sdr_daemon_fix28.c m7_strip_trailer: status ignored ((void)status + comment); magic/short/len checks kept.
  sim/fix28_hosttest.c: status 0x731d8001 must now PASS (was: must be refused). Host test PASS. Rebuilt with build28.sh:
  bin/s2_sdr_daemon.fix28 (private working log) sha256 995173ad... (old one kept at (scratch folder, not in the repo)).
  Hook blob m7fast UNCHANGED (85a755f2...).
- Flip fail->work (MEASURED): same hook blob, only the daemon fixed -> c1/c2/c3 all run on cmd 18 (m7_fast_n ~1050-1130,
  m7_mode_used = requested mode, demod=radio, no fallback). Command 16 is still the unchanged code in the same blob; it is the
  fallback (set-m7 off) and was not separately re-run live this round.

## Live numbers 12-08 (same session, ANT2 mask 0x04, 40 s segments, research/m7live/c0..c3 (private working log))
All four starts GOOD (> 7.7 pic/s, notes/bimodal-1208.md). header->end = median over full radio windows (bytes > 100000) of wt.csv
(whole run incl. a few s before the segment). M7 cycles = analog.status m7_demod_cyc_avg (avg of the last 64 replies, INCLUDES
empty/weak windows with ~0 demod, so it is lower than a full window).
- c0 fix26 (cmd 16): 21.2 windows/s, 8.10 pic/s, header->end 47.0 ms, no counter.
- c1 fix28 set-m7 0 (per-sample LDR, = cmd 16 code path): 21.9 windows/s, 8.06 pic/s, 47.5 ms, demod 12.49 M cyc, usb 2.04 M.
- c2 fix28 set-m7 1 (LDM4): 21.7 windows/s, 9.46 pic/s, 41.0 ms, demod 11.94 M cyc, usb 7.66 M.
- c3 fix28 set-m7 2 (LDM8): 23.6 windows/s, 9.89 pic/s, 37.0 ms, demod 9.57 M cyc, usb 3.66 M.
- So mode 2 vs fix26: header->end -10 ms (-21 %), windows/s +11 %, pictures/s 8.1 -> 9.9 (one run each, so pic/s also carries
  start-to-start spread; NOT a repeat-proven gain). Mode 0 = fix26 within noise (expected: same reads).

## M7 probe answer 12-08 (cmd 19, read-only, c1/peek_amask.txt)
- CCR 0x00040200: DC=0 and IC=0 -> L1 D-cache and I-cache are OFF on the AP M7. L1D present: 8 KB (64 sets x 4 ways x 32 B).
- MPU: 16 regions, CTRL=1 (no PRIVDEFENA). Regions 0-12 in use (R12 = our ring 0x73000000 4 MB); 13, 14, 15 FREE.
- Clock: 5,791,545 cycles over VTASK_DELAY(10) = 10 ticks -> ~579 MHz if the tick is 1 ms (ARGUED; tick rate not measured).
- 16 KB read bench from the ring (cycles per 32-bit word): LDR 50.1, LDRD 34.3, LDM4 17.9, LDM8 9.5 (5.3x LDR, matches NXP's
  4.4-6x). .bss (0x6118xxxx) LDR 24.8/word (also uncached), stack 1.8/word (TCM).
- What this means: with mode 2, reads are ~19 cyc/sample, so the rest (~40-60 cyc) is the compute (atan2 + UDIV); the next lever
  is compute, not memory. The cached-ring idea would need turning the D-cache ON for the whole core (CCR.DC=0) - risky, not tried.

## Fallback fix + A/B 12-08 09:00-09:15 (fix28 build 44230051, ANT2 mask 0x04, research/m7live/f*, (private working log) d*)
### Fallback root cause (MEASURED on the host, reproduced on the old source)
- Bug: when a cmd-18 reply was read whole but its content was refused (bad trailer), s2_recv_inner returned -1 ("stream out of
  step"). s2_recv then skipped the bundled R32 gain-word reply that wintime puts behind every capture. The next cmd-16 read got
  that R32 reply, failed, and the daemon dropped to the fix9 raw fallback with the USB stream still out of step. The old
  "stale discard" close/reopen of usbfs does NOT flush data the radio already queued. The startup ping had the same flaw.
- Fix (sim/s2_sdr_daemon_fix28.c, commit 33d8a3c + this one): s2_recv_inner returns 1 for "read whole, content refused" and -1 only
  for a real stream fault; the R32 reply is always read when r >= 0; m7_fall_back() switches to cmd 16 (status m7=off-FALLBACK,
  m7_fallback_reason=); s2_resync() drains EP_IN until 200 ms quiet on every stream fault and once at startup.
  GUARD added: RESYNC_MAX_US 5 s (radio streaming non-stop = protocol fault; counted usb_resync_guard= + stderr). No retry loops.
- New command `m7-failtest` (refuse the next good cmd-18 reply) and `m7-failtest stream` (leave the payload queued). Status line:
  usb_resync_n/bytes/last/errno/guard, m7_failtest_armed.
- Host test sim/fix28_hosttest.sh (fake USB FIFO, tests B1-B6) PASS; `--old <bak source>` reproduces the bug (cmd 16 -> -1, 5040 B left queued).
- Also found live: the new status line overflowed write_analog_status buf[512] (538 B) -> daemon died ~12 s in (f0, f1). Buffer
  is now 2048. f0-stalledstart/f1-statusoverflow are those dead runs.
### Live proof (f2, MEASURED)
- set-m7 2 -> frames 315..414 on cmd 18. m7-failtest -> m7=off-FALLBACK, reason=failtest, frames 414 -> 495 -> 605 (~22 win/s on
  cmd 16 alone, on the m7fast blob), uptime 27/31/36, usb_resync_n stayed 1 (startup, 0 B). Content fallback PROVEN live.
- NOT PROVEN live: `m7-failtest stream` (host-tested only). After re-sending set-m7 2 at uptime ~39 the radio frames froze at 648
  (uptime still advancing, daemon alive, no stderr, failtest never consumed because no reply came); set-m7 off did not revive it.
  Looks like the known radio stall (it also hits fix26), cause not traced; re-arming mode 2 after a fallback is a manual path only.
- Confound found: the earlier c1-c3 fix28 runs used set-antenna 1, NOT amask 0x04 (swap_daemon.sh had no fix28 in the ANT2 list;
  fixed in 33d8a3c). d1/d3 below are on mask 0x04 like fix26.
### A/B (MEASURED, interleaved, fresh swap each, 30 s segment, score_live.py + hdrend.py; good start = >7.7 pic/s)
- d0 fix26          : BAD start , 21.2 win/s, 4.15 pic/s, header->end 46.4 ms
- d1 fix28 set-m7 2 : GOOD start, 25.0 win/s, 8.83 pic/s, header->end 36.7 ms
- d2 fix26          : BAD start , 20.8 win/s, 4.08 pic/s, header->end 46.7 ms
- d3 fix28 set-m7 2 : BAD start , 24.9 win/s, 4.44 pic/s, header->end 36.4 ms
- Bad vs bad: fix26 mean 4.12 pic/s (spread 4.08-4.15), 21.0 win/s, 46.6 ms; fix28 m2 4.44 pic/s (one run), 24.9 win/s, 36.4 ms.
- Good vs good: no fix26 good start in d0-d3 (2/2 bad), so the fix26 good reference is c0 (same session, 40 s seg): 8.10 pic/s,
  21.2 win/s, 47.0 ms. fix28 m2 good: d1 8.83 and c3 9.89 (c3 has the set-antenna-1 confound) -> mean 9.36, spread 8.83-9.89.
- Start-independent numbers (MEASURED, all 6 runs agree): windows/s +18 % (21 -> 25), header->end -10 ms (46.5 -> 36.5, -21 %).
  Pictures/s is dominated by good/bad start (ARGUED: n = 1-2 per cell, so the pic/s gain is not repeat-proven, but never worse).
- Verdict: fix28 mode 2 is equal or better in every cell; nothing broke in normal running. Left running as the standard (09:14).
### Standard = fix28 mode 2 (since 12-08 09:14) - commands
- Make it the standard (stop the logger FIRST, own command), then swap, then logger:
    pkill -f '[s]tall_logger'
    cd <repo root> && tools/swap_daemon.sh --std fix28      # pushes bin if changed, ODJI_HOOK=m7fast, mask 0x04, m7=2 is the daemon default
    cd tools && FIXV=fix28 setsid nohup ./stall_logger.sh >/dev/null 2>&1 &
  The logger's full-swap ladder calls swap_daemon.sh --std $FIXV, so fix28 restarts with the m7fast blob + mask 0x04 + m7 2.
- Undo (back to fix26):
    pkill -f '[s]tall_logger'
    cd <repo root> && tools/swap_daemon.sh --std fix26
    cd tools && FIXV=fix26 setsid nohup ./stall_logger.sh >/dev/null 2>&1 &
- Live switch without a swap: `echo 'set-m7 off' >> /data/local/tmp/odji/analog.cmd` = plain cmd 16 on the same blob.
- Open: stream-type fallback NOT PROVEN live; the f2 freeze after re-arming set-m7 2 is untraced (watch the stall logger's
  counts on fix28 vs fix26 over the next hours).

Note: run-folder names mentioned in these notes (research/..., scratch folders) are the private raw-data folders and are not part of this repository.
