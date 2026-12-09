Copied from the working log on 2026-12-09.

# TRIED.md: what was tried, what it gave, what is still untested (start here before proposing ANYTHING)

Made 2026-12-08 ~07:15 from every repo note + the chat working notes (chat ids where no repo file has it).
Why it exists: on 12-08 the stall cause was found twice in one day, and "re-arm the DMA" (failed in fix17) was proposed again.
Updated 12-08 ~09:30 from three adversarial reviews of our failed tries: research/adversarial-stall-1208.md (private working log) (= STALL-REV),
research/adversarial-deadthird-1208.md (private working log) (= DEAD-REV), research/adversarial-antpic-1208.md (private working log) (= ANT-REV). Rows they changed carry
"[REV 12-08 ...]". MEASURED/ARGUED labels are the reviews' own.

## NEXT CHEAP LIVE RETESTS (from the 12-08 adversarial reviews; ranked; exact commands in the cited lines)
Stop the stall logger first in each (`pkill -f '[s]tall_logger'`, own call) so it cannot auto-swap mid-test; restart it after.
1. Daemon-only quick restart with the pipe quieted (`set-presend 0` + `set-mode digital`, then pkill + start), CONTROL vs TEST. Suspected stupid reason: a capture/R32 reply still in flight, and the new daemon pings ONCE with no drain (sim/s2_sdr_daemon_fix26.c:2336-2340). Win = daemon A/B inside one bring-up (~5 s/swap), NOT a stall cure. Commands: research/adversarial-stall-1208.md (private working log):99-120.
2. Stall snapshot: add r32 reads of the DMA head 0x5002001c..0x50020004 (highest first; 0x50020000 faults) + `dump-wintime` (slotw = DUMP_CTL read-back during capture) to tools/stall_logger.sh BEFORE its auto-swap, so the next NATURAL stall records them; the healthy half fits in <100 s. Commands: research/adversarial-stall-1208.md (private working log):54-70.
3. ANT3 vs ANT2 with the ESP moved/rotated (other side of the goggles or ~1 m), one bring-up, `set-amask` 0x08/0x04 x2, ANT3 first; compare median rms_x10 per gain phase, not only pic/s. Commands: research/adversarial-antpic-1208.md (private working log):47-61.
4. Skip toggle inside ONE start: `set-skip` 0/54/0/54 x 15 s (the fix6 skip, now standard). First check in source that the hook honours a2 in CMD_FM_DEMOD; pic/s only checks for harm (a gain needs a roll/row metric). Commands: research/adversarial-antpic-1208.md (private working log):89-98.
5. Skip try2 one-line fix: sim/s2_sdr_daemon_fix21.c:584 `u32 ec = len == 0u;` -> `len <= 16u` (an empty window is a 16-byte reply), build as fix21b, one ~100 s toggle run; pass = sk_n > 0, expect at most a few %. Commands: research/adversarial-deadthird-1208.md (private working log):43-51.
6. [12-08 22:30, built, NOT run] Un-stick the capture DMA without a bring-up: write the never-touched head word 0x50020008 (rewrite 1, then 0->1) on a confirmed stall; falls to the full swap if frames do not rise. `FIXV=fix30d DMARESET=1` logger + `swap_daemon.sh --std fix30d`. Plan, risk, undo: research/dma-reset-plan-1208.md. (private working log) (0x38 toggle rejected: the hook already does it every capture.)

**How to use it**
- Before proposing a fix: find its line here. FAILED is a record, not a lock (owner: "we can revisit things, so nothing is a
  hard no, but we shouldn't be wasting time doing work twice when there are other untested solutions to try").
  A retry needs the NEW evidence named in its "retry if" column, said out loud. Otherwise pick from the UNTESTED lists first.
- After any test: add or update ONE line here (verdict + number + evidence file) in the same turn.
- Verdicts: FAILED / WORKS / PARTIAL / INCONCLUSIVE (ran, can't tell) / UNTESTED (proposed, never run).
- Line format: approach | version/file | result | VERDICT | evidence | retry if.
- A/B rule learned the hard way: separate bring-ups differ hugely; only toggles inside ONE bring-up, within ~100 s of it
  (before the stall), count (notes/gainsync-1208.md, (private working log) notes/gainhold-live-1208.md (private working log)).

---------------------------------------------------------------------------------------------------------------
## FOUND ALREADY (established facts: don't re-discover them)
- Radio cycle = 507 ms (506.996 +/- 0.022 ms), free-running stock firmware; it keeps cycling with our daemon stopped
  and ignores retunes/pokes (notes/fix13.md, notes/gatecycle_*.txt, (private working log) notes/live-1208b.md, (private working log) notes/poke_test.txt).
- Gain table record0 at 0x712161a4, byte3 cycles 0x0a -> 0x2b -> 0xec (~100/200/275 ms). 0x2b = 91 % pictures,
  0x0a = 61 % (36 % weak), 0xec = 85 % empty. Table = 88 RECORDS x 14 words, word0 = state (notes/gainlink-1208.md (private working log)).
- Holding the gain byte in RAM changes nothing (memfix #44; notes/gainhold-live-1208.md (private working log)). [REV 12-08 DEAD-REV section 3; #44
  disputed] NOT proven it is ONLY a phase marker: the real RX level steps ~20-30 dB per cycle in step with the byte (signed
  +10/+43/-20), and the low-level share of windows is unchanged by the hold (0.40 -> 0.36 etc.), so a real gain step to the
  minimum, set by a register we have not found, still fits. "Sticks 90-94 %" is self-referential (our r32 reads our own write).
- Dead phase (0xec): only the RX power accumulators 0x52041018/1c drop ~8000x/34000x. Channel word 0x0004095e, scan
  slots, chain/antenna block, gain-record words, RXDFE config words are all constant. Cause sits below what we can read
  (analog front end / gating) (notes/deadphase-1208.md (private working log)).
- The dead third is NOT the goggles transmitting: FCC SAR shows TX = 2 x 0.502 ms bursts per 10.13 ms frame
  (research/dead-third-filings.md (private working log)).
- [CORRECTED 12-08 07:02 by review] ANT2 and ANT3 are both 82-86 % empty in 0xec (notes/ant3-test-1208.md (private working log)). ANT0/ANT1/0x03/0x0c/0x0f were NOT really tested: hook_onradio.c:651 maps every mask except 0x08 to 0x04, so they ran as ANT2 (review: notes/ant3-review-1208.md (private working log)). Their 'half windows/s' was our bug (fix24.c:2563 pre-sent request ignores set-amask). ANT2 (0x04, our standard, set-antenna 1) stays standard; clean A/B DONE (notes/ant23-clean-1208.md (private working log)): ANT2 ~8.2 vs ANT3 ~5.7 picture windows/s, gap 3x segment noise, one bring-up; both ~85 % empty in 0xec. [REV 12-08 ANT-REV section 1] Third, read-back-verified number: ANT3 7.37 vs ANT2 8.86 pic/s (notes/ant4-live-1208.md, one segment each). ANT3 hears our ESP ~6 dB weaker in 0x0a on THIS bench (median rms_x10 861 vs 1778, MEASURED); SlayMedia's bench saw ANT3 ~2.6x the energy: transmitter position decides which antenna "wins" (ARGUED). "ANT3 avoids the dead phase" fails on our unit regardless (0xec muted on both).
- Truly dead time is ~105-145 ms of the cycle (20-28 %); the rest of 0xec still yields pictures. Live time per cycle is
  fixed by the radio and our windows already run back to back, so skipping/syncing cannot add pictures
  (notes/gainsync-1208.md (private working log)).
- STALL: the ONLY word that changes is the RX-dump DMA write pointer 0x5002005c -> 0, forever. Radio CPU, gain phases,
  power regs, descriptors keep running/identical. Onset ~106-249 s after bring-up (not constant; one run 446 s clean;
  stalls.csv spans 19-446 s, see CONTRADICTIONS 12),
  first change at the first capture after an empty window in the 0xec phase, no precursor in RXDFE/DTCM words
  (notes/stall-statediff.md, (private working log) notes/stall-onset-1208.md (private working log)). Found TWICE on 12-08. Only cure so far = full bring-up.
  [REV 12-08 STALL-REV section 1] BLIND SPOTS: the "+0x38 = 1 frozen" and "DUMP_CTL = 0 idle" readings are the hook's OWN
  end-of-capture writes (hook_ant4.c:597-598), and the DMA head 0x50020000..0x5002001c was never read (0x50020000 faults; diffs
  started at 0x50020020). A sticky halt/error bit there was invisible (retest 2).
- The hook already re-arms the DMA descriptor, zeroes +0x5c, pulses +0x30, toggles +0x38 and re-enables DUMP_CTL on EVERY
  capture (hook_ant4.c:544-566), ~2x/s for minutes inside every stall: "write the descriptor/pointer again" is dead (notes/fix17.md, (private working log) STALL-REV).
- Link-ctx block 0x712861ac.. never changes (240 samples / 18 s, ESP on/off); byte +0x11 (0x712861bd) reads 0x00
  (notes/gain_probe1.txt, (private working log) notes/slaygain-port-1208.md (private working log)).
- The radio firmware is the same build on fw 1400 and 1600 as seen from the outside; fw1400 addresses are valid here (notes/gainhold-1600.md, (private working log)).
- Hook-side limits: a 6th r32 read bundled per capture makes every capture 2 s (5 is fine) (STATUS 12-08 fix23 line);
  a 2 ms hook task with 88 read-modify-writes does not starve adb/USB (notes/gainhold-live-1208.md (private working log)).
- analog.cmd > 16 KB = commands silently ignored; swap_daemon.sh rotates it (notes/radio-gate.md 03:10).
- Old 3-4 fps was the VIEWER (gzip over adb), not the decoder (notes/live-view-speed.md, research/canvas-sender.md (private working log)).
- Moire / 2.92 MHz beat: goggles-side, not our harmonic trick (notes/goggles-as-analyser-results.md (private working log)). [REV 12-08 ANT-REV
  section 5] SETTLED by run11 WITH video (24 dumps, line autocorr 0.91-0.975; beat flat vs audio level;
  notes/run11-moire-with-video.md); run9 was a bare carrier because the ESP rebooted into offset 16. Open: the decoder turning
  the 6.5 MHz line into stripes (run11:11-12).
- Stock mode with a real bound DJI drone shows video: the radio hardware is fine ((private chat) 02:23).
- After a power cycle adb is gone; re-enable it with toolya (see its README).
- Owner principle (checked: right): fix each fault on the side that makes it; no transmitter "cheats" (bigger burst).

---------------------------------------------------------------------------------------------------------------
## 1. THE STALL (RX DMA write pointer 0x5002005c stops; picture freezes until a full bring-up) [12-09: LIKELY CURED by the settlegap add-on, see its row]
- Restart via tools/swap_daemon.sh (full bring-up) | swap_daemon.sh | ~20 seq/s back in ~45 s | WORKS (bandaid) | notes/radio-gate.md, STATUS | -
- Daemon-only restart (pkill + start, no bring-up) | - | "Sparrow2 AP hook ping failed" | FAILED, [REV 12-08] STUPID REASON likely (ARGUED, not run): the hook does NOT die with the daemon (endless loop, hook_ant4.c:767-1004); at pkill a presend capture / bundled R32 reply (~160 KB) is in flight, the new daemon does ONE ping with no drain (fix26.c:2336-2340) and reads stale bytes. Value = fast daemon A/B, not a stall cure (a fresh daemon = fix17 level 2) | STATUS chain item 1, STALL-REV section 3 | NEXT RETEST 1 (STALL-REV:99-120); if confirmed, ~15-line drain + 5x ping retry at open + SIGTERM drain
- fix15: stay on radio path after first lock | sim/s2_sdr_daemon_fix15.c | [REV 12-08] stuck after ~60-230 s (4 stalls at uptime 83-113 / 166-195 / 59-82 / 203-232 s), NOT "within 1 min"; = the same DMA stall; hdr_wait 499 ms | FAILED (its hypothesis "raw-path fallback causes it" refuted) | notes/fix15_soak.txt, (private working log) notes/fix15_stuck_timing.txt, (private working log) notes/radio-gate.md:95-96, STALL-REV section 4 | - (no retest)
- Stall logger + auto-swap bandaid, then logger v2 (ring buffer, recovery ladder) | tools/stall_logger.sh, notes/stall_log (private working log)/ | stalls logged at ~120-240 s uptime | WORKS (tool) | notes/stall_log/, (private working log) notes/fix17.md (private working log) | -
- Recovery ladder: resend settings + set-mode | logger v2 | no recovery, only full swap works; [REV 12-08] 36/36 real stalls "no" (the 2 "a WORKED" = baseline bug 03:33:06 + a start-up row); lines DID land (daemon not blocked, analog.cmd 133 B) | FAILED (lever cannot work: set-mode = SET_BW + TUNE scan-slot writes, settings = daemon knobs; none reaches the DMA engine) | (private chat) 03:36, notes/stall_log/rate.log, (private working log) STALL-REV section 2 | - (not worth a retest)
- **fix17: re-tune / BW change / RESTORE_DIGITAL from inside the daemon (scan-slot writes only, replies ignored)** [REV 12-08: it NEVER re-armed the DMA; level 1 rewrote the same values = no-op, level 2 flipped BW 5 -> 4; nothing touches 0x50020000 or DUMP_CTL; rec_level alternated ~8 s apart, not ~2.5 s] | fix17 (fix17.c:2343-2345) | recovered = 0 in 594 s | **FAILED** (test weak: wrong lever; result stands) | notes/fix17.md (private working log), (private working folder) STALL-REV section 1 | a DMA-ENGINE reset/disable/error-clear via the head regs 0x50020000-0x5002001c (NEXT RETEST 2 finds the bit first); NOT descriptor/pointer writes (the hook does those every capture)
- USB timeouts in daemon (rule out a USB hang) | fix17 | no USB hang; radio answers while DMA wp = 0 | WORKS (rule-out) | notes/fix17.md (private working log) | -
- r32 read flood or ESP-off idle as trigger | - | stall still happens / not the cause | FAILED (rule-out) [REV 12-08: the two test files are weak (flood = 60 reads on a fresh daemon, checked seconds later; ESP-off file has no times); the rule-out rests on OTHER evidence: fix16 stalls 03:21-03:54 with no r32 traffic, and an ESP-on stall at 02:44 (radio-gate.md:93). "Peeks bring the stall forward" is NOT ruled out (noise-level)] | notes/r32_flood_check.txt, (private working log) notes/esp_off_idle.txt, (private working log) STALL-REV section 5 | -
- WAIT_ACTIVE extra re-arms as trigger (hook re-arm storm) | fix18 on vs off | stalled at 237/249 (+8) s on, 69/179/108 s off | FAILED (not necessary: stalls with it off) [REV 12-08: 3 vs 3 separate bring-ups vs onset spread 19-446 s = could only catch a huge effect; BOTH arms still run the hook's base arm/freeze every capture (hook_ant4.c:544-557, :597-598), so that base sequence was never removed = untested candidate] | notes/live-1208b.md (private working log):19-24, STALL-REV section 5 | a hook that arms once and keeps the DMA in ring mode (UNTESTED 5)
- SlayMedia bugs (reply-size desync 298a990, gain rewrite starving USB 4e3b50b) present in ours? | read-through | both ABSENT in ours | WORKS (rule-out) | notes/slay-bugs-check.md (private working log) | -
- State diff working vs stalled | fix22-era peeks | only 0x5002005c flips | WORKS (finding) | notes/stall-statediff.md (private working log) | -
- Onset time series (49 words per capture) | fix23 | first change = DMA ptr, no precursor | WORKS (finding) | notes/stall-onset-1208.md, (private working log) research/stall-onset (private working log)/ | -
- SlayMedia/OpenDJI fix for it? | fee0426 "stopped RX ring" | they see it too (~25 min), only bring-up cures | INCONCLUSIVE (no fix exists) | research/slaymedia-branch-1208.md (private working log) | re-check their repo live, it changes hourly

- 2026-12-08 full-status diff, 7 stalls vs 3 healthy (offline) | research/stall-status-diff-1208.md (private working log) | only no-fresh-samples fields differ (link, signal_db fixed -31, color_locked; demod/m7 counters frozen); USB, hook replies (500 ms timeout), DUMP_CTL read-back 0x04010001, display all keep running; reply status (= base+0x5c) 0 from the first stalled window, 4/4 dumps; sudden (1 window), uptime 95-244 s, always dead 0xec phase after an empty window (6/6, ~50 % chance each); the 0 is the hook's OWN reset write (hook_m7pick.c:562): the DMA never starts after arm | WORKS (finding; cause NOT PROVEN) | research/stall-status-diff-1208.md (private working log) | patch sim/patches/03-stall-logger-dmablock.patch: read 0x5002005c..20 + DUMP_CTL 0x71203634..54 healthy vs stalled (+0x10 sub-frame count tells front end vs DMA engine)
- 2026-12-08 22:13-22:20 DMA block + DUMP_CTL read in 3 stalls vs 4 healthy (patch 03, fix30 ANT2) | live | 30 of 32 words identical; only 0x5002005c (ptr -> 0) and DUMP_CTL+0x10 0x71203644 differ: 18 healthy vs 216-217 in a stall = samples ARRIVE, the DMA engine is the dead part; no status bit to clear | WORKS (finding) | research/stall-dmablock-1208.md (private working log) | radio write: re-arm DMA channel (0x50020038/0x50020008 toggle, re-write 0x5002002c/28) = main chat decision
- 2026-12-08 22:35-22:52 DMA reset: w32 0x50020008 = 1 (e1) and 0 then 1 (e2) on a live stall (fix30d, DMARESET=1, ANT2) | tools/stall_logger.sh dmareset() | 4/4 stalls no change in any read (ptr 0x5002005c stays 0), full swap still needed; loss 51-63 s only because a/b skipped (std 74-76 s) | FAILED (0x08 is not the reset) | research/dma-reset-live-1208.md (private working log) | next: read 0x4000504c..0x400050b4; skip a/b in std ladder
- 2026-12-08 22:56-23:08 clock/reset block 0x4000504c..0x400050b4 (27 words) read healthy vs stalled + ladder a/b skipped | tools/stall_logger.sh (CLKADDRS, LADDER_AB=0), tools/safety_read.sh | all 27 safe to read; identical healthy vs stalled in 3 stalls (only DMA ptr 0x5002005c and DUMP_CTL+0x10 differ, as before); picture loss 46-47 s (5 stalls) vs 74-76 s with a/b | NO clock/reset candidate in this block; shorter ladder KEPT | research/stall-clockblock-1208.md (private working log) | retry if a write test on this block is ever proposed: it would need new evidence, nothing here moves with the stall
- 2026-12-08 23:10-23:21 SWAPFAST swap (ready-poll + one settings append) live, now DEFAULT | tools/swap_daemon.sh (SWAPFAST=0 = old path) | swap 23.7 s x3 vs 35.2 s old; PICLOSS 35/35/35 s vs 46-47 s; 0 failures, 0 GUARD | WORKS (kept) | research/swapfast-live-1208.md (private working log) | next: cut ~7 s detection, settle 1 s; watch SLOWSTART (1 of 4 fast starts fired)
- 2026-12-08 23:26-23:35 BRINGUP_TRIM cuts 3-5 (LK prompt waits, poll AP right after trigger, no 2nd setprop/0.6 s) live, now DEFAULT | OpenDJI sdr/s2_ap_bringup.py + sdr/sparrow2_lk_dump.py (BRINGUP_TRIM=0 = old) | swap 14.9 s x4 vs 23.6 s; PICLOSS 27/27 s vs 35 s; 0 GUARD | WORKS | research/bringup-trim-live-1208.md (private working log) | cut 6 (3.5 s after sdrs_agent) not done: no RFIC-ready marker
- **2026-12-08 23:38-00:39 m7pick-settlegap add-on: wait up to 2 ms before a capture arm that comes < 2 ticks after the last freeze (likely ROOT CAUSE: re-arm right after stop with no settle, hook_m7pick.c:552-555)** | bin/s2_ap_hook_g3.m7pick-settlegap.bin, (private working log) sim/patches/stallrc-1208-arm-settle-2ms.patch; HOOK_VARIANT (default settlegap for fix30; `HOOK_VARIANT=` = plain m7pick) | 0 stalls in 40 min (one bring-up ran 2400 s) vs plain m7pick 8 in 20 min control right after (0.40/min); locked 11.8/s vs 10.5/s; decoder fps 22.1 vs 24.0 (-6 % = fewer junk/empty windows, not a loss; wait costs ~0.9 % wall time; shorter wait would bring the race back: research/settlegap-fps-1209.md (private working log)) | **WORKS (kept, DEFAULT; cure likely; owner 12-09 01:10: long soak not needed, the stall logger keeps watching in normal use)** | research/stall-rootcause-1208.md, (private working log) research/stall-rootcause-review-1208.md, (private working log) research/settlegap-live-1208.md (private working log) | soak hours; if a stall ever returns, read its stall_*.txt before anything else
### UNTESTED for the stall, try next (ranked) [12-09: mostly moot if settlegap holds; keep as the fallback list]
1. Do the full radio-chip restart ON the goggles, without the PC (what swap_daemon.sh does that the daemon can't),
   triggered by the daemon when wp = 0. Turns a 45 s PC-side outage into a short on-device one. (notes/fix17.md (private working log)
   "What a full swap_daemon.sh does that the daemon cannot (next route)")
2. Find what feeds the DMA: the sample stream from the front end into the RX-dump DMA (onset is always in the 0xec
   dead phase right after an empty window: is the DMA starved by the gate and never restarted?). Map the regs that
   start the dump engine, not the pointer (notes/stall-onset-1208.md (private working log)).
3. Hook returns an error bit / len 0 when the DMA start times out, instead of "OK" with stale memory; daemon drains the
   pipe on error (s2_recv never does) (notes/slay-bugs-check.md (private working log) A-C). Better detection, maybe earlier cure.
4. Avoid requesting a capture right after an empty window in 0xec (the onset spot). Cheap daemon rule; unproven that
   it prevents anything (derived from notes/stall-onset-1208.md (private working log); not proposed elsewhere).
5. SlayMedia one-shot rapid-fire restart each iteration instead of a ring (hook.c:775-782) (research/slaymedia-branch-1208.md (private working log)).
   [REV 12-08] The opposite is also untested: arm ONCE and keep the DMA running in ring mode, i.e. remove our hook's own
   per-capture arm/freeze sequence, a live trigger candidate (onset = first arm after an empty window) (STALL-REV section 5).
6. [REV 12-08] Read the DMA head 0x5002001c..0x50020004 + slotw healthy vs stalled (NEXT RETEST 2; STALL-REV:54-70).

---------------------------------------------------------------------------------------------------------------
## 2. THE DEAD THIRD (the receiver hears nothing for part of each 507 ms radio cycle: ~24 % of TIME on our window path (20-28 %, dead_len 105 ms = 21 %); ~170 ms = 1/3 on the gate-scan; the 0xec LABEL covers 56-58 % of windows) [REV 12-08 DEAD-REV section 6]
- Antenna round robin mask 0x03 vs 0x0c (bare ctl) | live_ant01_check.py, 7ff06ee | all chains dead together | FAILED (not antenna) | notes/ant01_check.txt, notes/radio-gate.md:75-80 | -
- **Every chain alone + combined (ANT0..3, 0x03, 0x0c, 0x0f)** | fix24 set-amask | ANT2+ANT3 82-86 % empty in 0xec; ANT0/1/combos never reached the radio (ran as ANT2) | **PARTLY TESTED (see review)** | notes/ant3-test-1208.md (private working log) | a chain is ever seen alive during 0xec
- Retune poke after each capture (same ch / off ch) | live_poke_test.py | dead 33 / 31 / 32 % | FAILED, on arm B only [REV 12-08: arm A (same channel `tune 095e`) was a NO-OP: tune_5g_sync returns at once when already on that channel; loop step 40 vs 44 ms. Arm B (0960 then 095e, step 339 ms) was a real retune and still 32 % dead = stands] | notes/poke_test.txt, DEAD-REV section 5 | a different poke than a tune (no retest needed)
- Scan-slot flag flip (low16 of 0x71286ab8) | fix14 w32 | write stuck, 21.9 -> 22.4 seq/s (noise) | FAILED [REV 12-08: TEST WAS WEAK: slots are only consumed at a tune and no tune happened during the test; tune_5g_sync ORs the flag back, so even flip + retune only tests "applies at tune"; low value] | notes/fix14.md, DEAD-REV section 5 | flip, then force a real retune (tune 0960, then 095e)
- NOP at 0x7103012e in bring-up | s2_ap_bringup_hold.py | gate unchanged | FAILED [REV 12-08 weak spot: nobody showed this call runs periodically; return-at-entry killing the radio only proves it runs once] | notes/radio-gate.md:41-46, (private chat) 01:06, DEAD-REV section 5 | L1C code reading shows 0x710300D0 sits on a timer path
- Return-at-entry 0x710300D0 | s2_ap_bringup_entry.py | radio died at sdrs_agent start (restored) | FAILED | notes/radio-gate.md | partial-return variants
- Cloud-121 2-word gate patch (0x71030124/28 + flag) | - | NOT RUN: patch words never published; authors walked it back | UNTESTED | research/c121-setup-diff.md, (private working log) notes/fix14-and-dump-plan.md (private working log) | they publish the bytes
- Hold the gain byte (see section 3) | fix20 | no change | FAILED | notes/gainhold-live-1208.md (private working log) | -
- **Skip the dead phase** try1 (gain-based) | fix21 set-skip (fix21_try1.c) | 7.90 -> 6.06 pic/s (-23 %; segments 7.76/7.74 vs 5.86/6.66) | **FAILED as built** [REV 12-08: the loss came from HOW it was built, not the idea: it keyed on the 0xec LABEL (~275 ms, only ~105-145 ms truly dead) so it slept 57 % vs ~24 % dead; first window after waking was never in 0xec (sk_early=0) and the trim stepped only -0.5 ms per wake. The idea's ceiling is still small (windows are pipeline-paced; only the dead-to-live edge alignment can gain)] | notes/gainsync-1208.md, (private working log) DEAD-REV section 2 | - (NEXT RETEST 5 answers the same question without the label error)
- Skip try2 (dead/empty-based) | fix21 | 8.01 vs 8.04 = skip=0 vs skip=0 (segments 8.00/7.81/7.84/8.26, no pattern) | **UNTESTED (NEVER RAN: bug)** [REV 12-08: sim/s2_sdr_daemon_fix21.c:584 `u32 ec = len == 0u;` but an empty window is a 16-byte reply (1093 of 1095 T2 empties had bytes = 16, none 0), so g_sk_n stayed 0 and nothing was deferred; the sim fed len 0 (fix21_sktest.c:19) so it engaged there] | notes/gainsync-1208.md (private working log), (private working folder) DEAD-REV section 1, memfix #47 | NEXT RETEST 5: `len <= 16u`, rebuild as fix21b, one toggle run (DEAD-REV:43-51); expect at most a few %
- fix13 set-phase (one phase-timed capture per cycle) | fix13 | built; never run live as far as the notes show; same ceiling as skipping | UNTESTED | notes/fix13.md, notes/gainsync-1208.md (private working log) | -
- fix16 coast (hold lock through empty windows) | fix16 | 41-49 % locked both ways | FAILED (neutral) [REV 12-08: TEST WAS WEAK, metric blind to the goal: locked % counts h_gain >= 20, coast acts only on h_gain < 20 windows AFTER the bad window was drawn (fix16.c:1271-1287) and only when nA > 0 (fix16.c:1255), so the empty windows never reach it; 6 x 20 s ran past the ~100 s rule. Toggle landed (coasted 7-19 per 20 s). Ceiling now ~2-5 % of windows: FAILURE STANDS in practice] | notes/fix16_ab.txt, (private working log) ANT-REV section 3 | with a line-addressed frame store and a roll metric
- Gap-tolerant decode borrow (AnalogAscension coast/re-pull) | research only | fix9 already calls fm_cvbs_discontinuity | PARTIAL | research/gap-tolerant-decode.md | line store untried (below)
- Peek 4 radio blocks + RXDFE MMIO per capture | fix22 / fix22m | only power regs drop | WORKS (finding) | notes/deadphase-1208.md (private working log) | -
- Hypotheses refuted: own TX slot (FCC), ANT2<->ANT3 hop, logical channel hop (RF_CUR_NF constant, no 35 ms relock) | - | refuted | FAILED | research/dead-third-filings.md, (private working log) research/dead-third-antenna-hop.md (private working log) | real PLL/LO move not excluded: see UNTESTED 4
- Public sources (patents, papers, filings, code, CN forums) | research/dead-third-*.md (private working log) | nobody names a 507/169 ms gate | FAILED (nothing found) | each file's Verdict | new sources
- Empty windows count: 55 % empty = counting effect (empties ~32 ms, pictures ~60 ms) | - | guess fits numbers | PARTIAL | notes/empty-windows.md (private working log) | -

### UNTESTED for the dead third, try next (ranked: cheap + promising first)
1. Free, offline: are the cycle and dead edges multiples of an AR8030-style 5.634 ms frame (507 = 90 x, 169 = 30 x)
   or of the 10.13 ms TDD frame? Use our own wintime logs (research/dead-third-code-forums.md (private working log); dead-third-filings.md).
   First pass in live-1208b: 5.634 off by -64 us, 10.13 no: INCONCLUSIVE, needs a finer fit (notes/live-1208b.md (private working log)). [12-09 FITS NONE: per-run period 506.98-507.69 ms (each +-2-20 us) = not a fixed frame multiple, too much spread for clock drift = a re-armed SOFTWARE timer (research/dead-third-cyclefit-1209.md (private working log))]
   DONE 12-09: FITS NONE. Period differs per run 506.98..507.69 ms (1400 ppm, errors 2-20 us), so it is no fixed
   frame multiple; looks like a re-armed/software timer. research/dead-third-cyclefit-1209.md. (private working log)
2. Gap-tolerant decode with a line-addressed frame store: keep the last good line per row, so the dead third shows the
   previous picture instead of nothing (research/gap-tolerant-decode.md; fix16 note). Doesn't fill the gap, hides it.
3. SlayMedia's +0x11 link-ctx gain lock (section 3, #1): the only SlayMedia piece never run on our unit.
4. Wideband (bw 4) capture in the 0xec phase with a CW carrier on: did the LO move off-centre, or is the input muted?
   No build needed (research/dead-third-antenna-hop.md (private working log) Tests 3; notes/deadphase-1208.md (private working log) "Next").
5. Compare our bring-up image set / cp_nvram with Cloud-121's (za530_pro on wm1695); retune to 5828; their cycle is
   525 ms, upstream fw1400 was 110 ms: the cycle is setup-dependent (research/c121-setup-diff.md (private working log) "Suggested next checks").
6. Log res[0]/res[1] (cur, lock_ms) in gate-scan output (research/dead-third-antenna-hop.md (private working log) "Cheapest live tests" b).
7. Find what sets the 507 ms timer in the radio firmware (firmware-image analysis omitted from the public notes). [12-09 not found; period possibly set on the AP side]
8. SDRUART console: does local cmd 0x8018 fire only in the live thirds? (research/dead-third-code-forums.md (private working log) NEXT 3)
9. FelipeCris PR #6 IQ_FLAG_WAIT_ACTIVE + holdover (research/opendji-forks/REPORT.md (private working log):31); we already use a
   wire-compatible flag, so check the holdover part only.
10. Drone powered nearby: does the 507 ms period move (internal clock vs link)? (research/dead-third-papers.md)
11. Ask Cloud-121 for their patch bytes (social; owner must agree) (research/c121-setup-diff.md (private working log)).
12. Reading leads: 40C3 OcuSync talk, patents US9596026B2 / US8924044B1 / CN113342050B, CE/TELEC filings
    (research/dead-third-papers.md, dead-third-patents.md, dead-third-filings.md "Leads not followed").

---------------------------------------------------------------------------------------------------------------
## 3. GAIN
- Link-ctx words 0x712861bc/c0/c4 -4 / +6 (ESP on) | fix14 w32, tools/live_gain_step.py | seq/s and level sets unchanged | FAILED for "live gain" [REV 12-08: writes landed and were restored; strong cluster stayed -35..-38 dB at +6. TEST WAS WEAK for "applies on retune": never retuned, and never touched SlayMedia's byte +0x11 (all values kept 0x712861bd = 0x00)] | notes/gain_step2.txt, (private working log) DEAD-REV section 4 | a REAL retune (off-channel then back) right after the write (DEAD-REV:123-133; a same-channel tune is a no-op)
- "Same with ESP off" (gain_step1) | - | no signal, test void | INCONCLUSIVE [REV 12-08: void because the radio was in the SLOW/stalled state (signal_db -31 constant, 1.65 seq/s, 0 locked), not because the ESP was off] | notes/gain_step1.txt, (private working log) notes/slow-state.md (private working log):19, DEAD-REV section 4 | - (gain_step2 covers it)
- Read gain table per capture | fix19 | byte3 = phase label (see FOUND) | WORKS (finding) | notes/gainlink-1208.md (private working log) | -
- One-off write to all 88 "words" (wrong layout) | scratch p2.sh | polluted words, cleared by bring-up | FAILED (mistake) | notes/gainlink-1208.md (private working log) Try 1 | don't repeat
- One-off write of the 7 state words to 0x2b | fix19 w32 | holds >= 24 ms, radio rewrites by ~70 ms | FAILED | notes/gainlink-1208.md (private working log) Try 2 | -
- **Gain table hold, radio-side 2 ms task, 0x2b** | fix20 + gainhold hook blob | sticks 90-94 %, pic/s 8.85 -> 8.65, empty 49 % both | **FAILED** for "hold the RAM byte" [REV 12-08: "sticks" is self-referential; low-level share of non-empty windows unchanged by the hold (G3 0.40 -> 0.36, G4 0.42 -> 0.40, G2 0.39 -> 0.37) = the byte is a copy/label of something; the real RX level DOES step ~20-30 dB per cycle, so "dead cause is not gain" is NOT proven] | notes/gainhold-live-1208.md, (private working log) research/gainhold-live/wt_G*.csv, (private working log) DEAD-REV section 3 | the register that really sets the step is found: offline first, search l1c_bllk.bin for the code writing 0x712161a4 and what it writes next; then one raw-I/Q FFT of the 0xec phase (`set-demod arm`, DEAD-REV:99-109)
- Same, hold 0x0a | fix20 | 4.00 -> 3.70 pic/s | FAILED [REV 12-08: 4.0 pic/s is the bad-start level; if the 0x2b and 0x0a arms came from different bring-ups they compared across modes; each arm's own on/off toggle stays valid. Also in G4 (bad start) high-level windows gave 3 % pictures vs 78 % for low-level: the 0x2b phase may overload at 3 in on some bring-ups, nobody looked] | notes/gainhold-live-1208.md, (private working log) ANT-REV section 6, DEAD-REV section 3 | -
- Is the problem fw 1400 vs 1600? | compared radio build 1400 vs 1600 | same build | FAILED (not fw) | (private working log) | -
- Public gain knob search | research/rx-gain-control.md | none confirmed | FAILED; file is STALE (memfix #45) | - | -

### UNTESTED for gain, try next
1. SlayMedia link-ctx lock, faithfully: rewrite byte 0x712861bd (ctx+0x11) every 1-2 ms with rms feedback
   (rms_x10 > 6000 down, < 1500 up, every 4th frame) together with the 0x0a table hold (hook CMD_GAIN_CTL + daemon
   set-slayagc). Medium effort, hook rebuild. Our probe says the block never changes, so the value is what matters
   (notes/slaygain-port-1208.md (private working log) NEXT STEPS 2).
2. Retune-apply test: write one link-ctx field to an extreme, then force a retune, look for >= 6 dB shift
   (research/rx-gain-control.md steps 1-5; ~15 % confidence).
3. Raise picture share inside the live 0x0a state (36 % weak there) (notes/gainsync-1208.md (private working log) Next).

---------------------------------------------------------------------------------------------------------------
## 4. ANTENNAS
- Fixed ANT2 (set-antenna 1) | swap_daemon.sh:25 | standard; auto (set-antenna 0) gave 16-17 vs 22-24 seq/s fixed | WORKS | (private chat) 03:19, notes/radio-gate.md | -
- ANT3 alone (SlayMedia 0487589 "ANT3 2.5 % bad") | fix24, fix25 | [REV 12-08] 3.1 vs 7.6 pic/s was the fix24 half-rate presend bug (fix24.c:2563), not a radio result; clean one-start run 5.7 vs 8.2 (notes/ant23-clean-1208.md (private working log)); fix25 with mask read-back 7.37 vs 8.86 (notes/ant4-live-1208.md). ANT3 gets ~6 dB less from our ESP at 3 in (0x0a rms_x10 861 vs 1778), SlayMedia saw ANT3 ~2.6x stronger: result depends on TRANSMITTER POSITION | "ANT3 better": INCONCLUSIVE (bench geometry); "ANT3 avoids the dead phase": FAILED on our unit (0xec muted on both, rms 33 vs 50) | notes/ant3-test-1208.md, (private working log) ANT-REV section 1 | NEXT RETEST 3 (ESP moved, ANT-REV:47-61); dead-phase part only if ANT3 0xec rms rises, or their stream blob (CMD_FM_SIN_STREAM) is tested (ant3-review check C)
- All chains and combined masks | fix24 | see dead third | FAILED for the dead third | notes/ant3-test-1208.md (private working log) | -
- 4-chain capture 0x0f | fix24 | really ran as ANT2; 188 KB claim false (all replies 162832 B); halving = fix24 bug | INVALID TEST | notes/ant3-test-1208.md (private working log) | -

### UNTESTED for antennas
1. [ANSWERED by review: fix24.c:2563 bug, not the radio] Real ANT0/ANT1 test needs the on-radio hook mask mapping changed (hook_onradio.c:651) + register read-back.
2. 4-way AUTO diversity / dual-chain selection combining: not built; helps fading only, not the dead third [12-09 OFFLINE: old "MRC adds clicks" was a counter artefact (sync-tip peaks); weight bug fixed (Twotoz envelope-moment); fixed MRC + 7-tap EQ beats ANT2 at every synthetic SNR; M7 ~55-60 cyc/pair; next = M7 speed test, then weak-signal live (research/combine/mrc-fix-1209.md (private working log))]
   (notes/ant3-test-1208.md (private working log) finding 4). `probe4` in fix24 is built but never run.

---------------------------------------------------------------------------------------------------------------
## 5. FRAME RATE, VIEWER, SLOW STATE
- fix7 async USB prefetch | fix7 | err -71 / hang; big sync read knocked USB off (power cycle) | FAILED [REV 12-08: TEST WAS WEAK: both tries ran on a possibly dirty USB state (attempt 1 right after a 15-min USB drop-off, attempt 2 after attempt 1's EPROTO, no power cycle); struct layout checked, no typo. Low value now: fix8/fix9 already deliver the overlap, windows run back to back at ~22 win/s] | notes/frame-rate.md:16,34-36, (private chat) 21:55, ANT-REV section 4 | a capture shows USB time between windows > 5 ms; then queued same-size bulk reads
- fix8 demod in 2nd thread | fix8 | 4.30 -> 5.85 seq/s | WORKS | notes/frame-rate.md | -
- fix9 FM demod on the radio (SlayMedia port) | fix9 + onradio hook | 6.00 -> 10.37 seq/s, 88 % locked | WORKS | notes/onradio-demod.md | -
- Goggles-side canvas sender (RGB565 + LZ4) | odji_canvas_tx, 785641e | 13 ms/frame, owner saw 11.9 fps | WORKS | research/canvas-sender.md, (private working log) notes/live-view-speed.md | -
- fix10 sleep/presend/window | fix10 | base 7.9, sleep0 9.5, presend 10.1, win15 20.1 seq/s (less video each) | PARTIAL (options) | notes/fix10.md | -
- fix11 two demod threads | fix11 | 9.73 vs 9.92 seq/s, locked 74 -> 87-89 % | PARTIAL | notes/fix11.md | -
- fix12 set-gate 0 | fix12 | 16-17.6 seq/s, partial windows, lock 53/41 % | PARTIAL; later STANDARD (fix14 + gate 0 + set-antenna: 20.2 seq/s) | notes/fix12.md, notes/fix14.md | -
- Kill orphan viewer loops on goggles | - | 10.00 -> 10.62 seq/s | WORKS | (private chat) 23:44 | -
- Upstream OpenDJI raw stream | paper review | not gapless (122.88 MB/s ring vs 25.5 MB/s USB) | FAILED (paper, never run) | research/upstream-raw-stream.md | upstream changes gating
- Slow state ~2 fps (demod frames frozen, signal_db -31) | - | fresh swap clears it | PARTIAL (bandaid; root cause open) | notes/slow-state.md, (private working log) notes/radio-gate.md end | -
- tools/live_fps_now.py switches the ESP OFF at its end (gotcha) | - | - | FACT | (private chat) 02:41 | -
- fix28 + hook m7fast (cmd 18 faster radio-side demod, set-m7 0/1/2) | fix28 | first "fails live" was OUR DAEMON: m7_strip_trailer() refused replies with status != 0, but status is the capture word (ring wp | wrapped), never 0; fixed. Then one run each: mode 2 9.89 vs fix26 8.10 pic/s, header->end 37 vs 47 ms | WORKS (gain not repeat-proven: one start per arm) | notes/m7-speed-1208.md "Cause found + fixed" / "Live numbers" | open: the fallback branch after a rejected cmd-18 reply froze the loop (likely stale pre-sent reply -> s2_recv -1, the same no-drain family as NEXT RETEST 1)

### UNTESTED for speed
1. Lower Sparrow sample rate / narrower filter (snokvist/wifi-sdr) (research/analog-speed-other-projects.md).
2. line_hold / burst_lock (fpvDROID) (same file).
3. Queued same-size bulk reads (kepyur) instead of fix7's scheme (same file).
4. A real picture-quality metric instead of "locked >= 20 hsyncs" for gate A/Bs ((private chat) 23:53).

---------------------------------------------------------------------------------------------------------------
## 6. DECODER LOCK, ROLLING, MOIRE, PICTURE
- colourfix1 (burst vs noise, line hysteresis, colour needs sync, chroma cap 8) | bin/s2_sdr_daemon.colourfix (private working log) | NTSC CLR, correct bars, B62 | WORKS | notes/decoder-colour-fix.md | -
- colourfix2 (interlace relock, VI black) | fix2 | picture shifted ~120 rows on old ESP signal | PARTIAL | notes/decoder-fix2.md (private working log) | -
- colourfix3 (reset per capture window) | fix3 | bars at row 0, rows after window stale | PARTIAL (was kept on air) | notes/decoder-fix2.md (private working log) | -
- colourfix4 (place lines across gaps) | 82acf35 | sim 33 -> 0 junk windows; on air judged "not better" from 3 stills | INCONCLUSIVE (Claude-vision verdict, level swinging -33..-87 dBm) [REV 12-08: TEST WAS WEAK: 3 stills per arm from random 507 ms gain phases, one swap per decoder = separate bring-ups, one pass; colour 3/5 vs 3/5 and 4/5 = identical] | notes/fix4-on-air.md (private working log):11-19, STATUS 20:58 concern, ANT-REV section 2 | a per-row scorer exists; port fix4 placement to the radio int8 path (process_radio_frame, fix26.c:1613) and replay-score fix3 vs fix4 on saved fmdump_*.bin
- fix5 rolling fix (fake broad pulses early in window) | c64e947 | replay wrong-row lines 16.8 -> 1.1 %; live fix3 = fix5, both roll | PARTIAL | notes/rolling-cause.md, notes/rolling-live-vs-replay.md | -
- fix6 skip first 5.4 ms of window | fix6 | [REV 12-08] kept as STANDARD bandaid (set-skip 54; carried since fix9, fix26 sends want.a2 = g_skip_pairs on every radio request, fix26.c:2641/2687); live win never measured. The old "showed nothing live" was judged on the ~1 fps gzip viewer, A/B by separate swaps, one fix6 arm found DEAD from a failed swap; owner said "better maybe, rolling a little less" | PARTIAL (standard, unmeasured) | notes/rolling-live-vs-replay.md, (private chat) 21:41-22:31, ANT-REV section 3 | NEXT RETEST 4 (set-skip toggle in one start, ANT-REV:89-98); a gain needs a roll/row metric
- Audio subcarrier level bisect | ESP | -45/-35/-30 dBc clean, -25 dBc heavy moire | WORKS (measured) | STATUS 20:25 | -
- Is the moire made by our 2nd-harmonic trick? | harmonic sim 64 cases | sim says no | FAILED (hypothesis) | notes/harmonic-moire-sim.md (private working log) | -
- Goggles as analyser: beat flat across audio/amp settings | 8362e0d | "goggles chain" | WORKS (finding) [REV 12-08: settled by run11 WITH video (24 dumps, beat flat vs audio); run9's bare carrier = ESP rebooted into offset 16 and run9 never read `bars status`] | notes/goggles-as-analyser-results.md, (private working log) notes/run11-moire-with-video.md, ANT-REV section 5 | - (open is the decoder side: 6.5 MHz line -> stripes, run11:11-12)

### UNTESTED for lock / picture
1. Objective per-row scorer over many snapshots at equal level, then redo fix3 vs fix4 (STATUS 20:58 concern).
2. [DONE by run11, notes/run11-moire-with-video.md] Re-capture I/Q with video confirmed to settle the moire source.
3. Decoder notch for the 6.5 MHz audio / 2.92 MHz beat (no longer on hold: run11 settled the source as goggles-side).
4. Blank/crop VI junk lines; PAL path; real analog VTX (owner plans to buy one) (STATUS "Open", TODO.md (private working log)).

---------------------------------------------------------------------------------------------------------------
## 7. TEST TRANSMITTER (ESP32-S3, and OTHER
- S3 2nd harmonic of 2792 MHz -> 5584 MHz | fpv-bars-tx | -38..-40 dBm at 3 in, bars received | WORKS | notes/test-transmitter.md, (private working log) notes/s3-harmonic-levels.md | -
- 16 MHz digital offset | - | nothing received | FAILED [REV 12-08: TEST WAS WEAK: one try, the very first on-air attempt, never repeated; likely the ESP's own TX baseband filter edge (video at ~13-19 MHz baseband; ARGUED, from memory unchecked). Low value: offset 0 works, no LO leak/image above ~-35 dBc. Gotcha: `bars h2` and boot default set offset 16, always read `bars status`] | STATUS "Numbers learned", ANT-REV section 5 | a spur ever matters: sweep offsets 2/4/8/12/16 with the goggles as analyser
- Interlace 262.5 + serrated V-sync + 6.5 MHz audio | 67bb62e | sim-proven, on air NTSC CLR | WORKS | STATUS 20:25 | -
- ESP console hangs on a 2nd `bars h2` | - | needs watchdog reset | OPEN bug | STATUS 20:48 | -
- Scan 5650-5920 MHz with a real DJI drone (daemon stopped) | - | flat, no downlink seen | INCONCLUSIVE | (private chat) 02:20 | other band / link mode
- Other ESP32 chips / Wi-Fi cards as 5.8 GHz TX | - | only S3 harmonic or C5 viable | PARTIAL | notes/test-transmitter-leads.md, notes/esp32-over-air.md, notes/other-esp32-5g8.md, notes/wifi-card-tx.md | -
- November routes to video-in (DUML probe, USB sniff of DJI Assistant, DLNA streaming, hardware fw extract, retail root) | (private working log) | mostly closed; ADB via toolya WORKS (11-30) | mixed | (private chat) | -
- DLNA "Wireless Streaming" as no-root video-in | - | feasible, high latency, never built | UNTESTED | (private chat) | owner only wants to watch, not fly

## PARKED (owner)
- OpenG3 boot-persistence (auto-start our decoder at boot): research/openg3.md, (private working log) TODO.md (private working log) 05:10 block. Don't investigate.

---------------------------------------------------------------------------------------------------------------
## CONTRADICTIONS between notes (cite both; not resolved by guessing)
1. "ant3" in notes/ant01_check.txt is mask 0x03 (ANT0+1) per notes/radio-gate.md:75-77, but
   notes/slaygain-port-1208.md (private working log):55-56 reads it as hardware ANT3. Superseded by notes/ant3-test-1208.md (private working log) (real ANT3 tested).
2. Dead share: "~1/3" (STATUS, radio-gate) vs 0xec = 56-58 % of windows (gainlink, deadphase) vs truly dead ~20-28 %
   (gainsync). Different definitions: phase label vs empty replies vs dead rms. [REV 12-08 DEAD-REV section 6] Use ~24 % of
   TIME for the window path; 56-58 % is windows carrying the 0xec label (empties are short + label covers the live tail); 1/3
   is the gate-scan (1 ms probes, daemon stopped). STILL UNEXPLAINED: gate-scan 170 ms vs window-path ~105-145 ms.
3. STATUS says "skipping the dead phase doesn't help": only try1 (-23 %, lost by how it was built, DEAD-REV section 2) and
   the sim support it; try2 NEVER RAN (len == 0 bug, fix21.c:584, DEAD-REV section 1; memfix #47).
4. research/rx-gain-control.md "SlayMedia has no later gain commits" vs research/slaymedia-branch-1208.md (private working log) (3135b7f,
   4e3b50b, 298a990 table hold). rx-gain-control.md is STALE (memfix #45). notes/radio-gate.md 02:30 "b85cd33 not a new
   lead" vs STATUS 06:15 "+0x11 never tested": gain_step2 wrote other bytes, not +0x11, so STATUS is right.
5. research/slaymedia-branch-1208.md (private working log) "gain table address on 1600 NOT known" vs notes/gainhold-1600.md (private working log) and
   notes/gainlink-1208.md (private working log) (address read live on 1600, valid).
6. notes/gainlink-1208.md (private working log) "0x2b is best, holding it should help" vs notes/gainhold-live-1208.md (private working log) (no help; CORRECTED #44).
   SlayMedia holds 0x0a ("the clean step"); our data says 0x2b gives most pictures.
7. [SETTLED 12-08 by notes/run11-moire-with-video.md, ANT-REV section 5] Moire: notes/goggles-as-analyser-results.md (private working log) "goggles
   chain" vs notes/replay-real-iq.md (run9 was a bare carrier). run11 with video: beat is goggles-side.
8. Stall timing: STATUS "SlayMedia saw it once ~25 min after bring-up" vs our onsets 106-249 s (different setups).
9. Cloud-121 README 3352eae "patch stopped the ~525 ms off-windows" vs their todo.md "gate not reproducible, hold 1 and
   hold 0 both fine" (research/c121-setup-diff.md (private working log)).
10. research/dead-third-antenna-hop.md (private working log) "ANT0/1 untested" vs notes/ant01_check.txt (tested 01:50). Antenna-hop is older.
11. fix21 source guard "ec length 50 ms..0.8 P" vs notes/gainsync-1208.md (private working log) "30 ms..0.6 P".
12. Stall onset range: FOUND "~106-249 s" (notes/stall-onset-1208.md (private working log)) vs stalls.csv 19-446 s, most 100-240 s
    (STALL-REV "Conflict with the brief"); fix15 soak 59-232 s (notes/fix15_soak.txt (private working log)). A stall-side retest cannot be
    guaranteed inside 100 s.
13. Gain byte: memfix #44 / notes/gainhold-live-1208.md (private working log) "byte only marks the phase" vs DEAD-REV section 3 (the real RX level
    steps ~20-30 dB per cycle with the byte; only "holding the RAM copy does nothing" is proven). #44 disputed 12-08.
14. Stall evidence: notes/stall-statediff.md (private working log) + notes/fix17.md (private working log) "Live evidence" (+0x38 frozen, DUMP_CTL idle) vs STALL-REV
    section 1 (those are the hook's own end-of-capture writes, hook_ant4.c:597-598; say nothing).
15. notes/fix17.md (private working log) "every ~2.5 s ... ~10 attempts in 6 min" vs p2.log (rec_level alternating ~8 s apart for 6 min) (STALL-REV section 1).
16. notes/stall_log/LOGGER_V2.md (private working log) "daemon blocked in usb_start_wait_urb, cannot read commands" vs notes/fix17.md (private working log) (captures time
    out at 500 ms, commands read between) (STALL-REV section 2). LOGGER_V2.md (private working log) now carries a correction line (memfix #50).
17. notes/slow-state.md (private working log) "No fix15 built" vs notes/radio-gate.md:95-96 (built and soaked) (STALL-REV section 4). Corrected (memfix #51).
18. ANT3 level: SlayMedia 0487589 "ANT3 ~2.6x the energy on the bench" vs our ANT3 ~6 dB WEAKER (ANT-REV section 1). Argued:
    transmitter position.
19. ANT-REV section 6 lists "fix21 skip try1/try2" as SAFE A/Bs (one bring-up) vs DEAD-REV section 1 (try2 never ran: both arms were
    skip=0). Both true: the design was safe, the code never engaged.
20. ANT-REV section 6 lists fix16 coast as SAFE (one bring-up) vs ANT-REV section 3 (6 x 20 s = 120 s, past the ~100 s rule).

---------------------------------------------------------------------------------------------------------------
## A/B verdicts possibly mixed by good/bad starts (ANT-REV section 6; bimodal 8 vs 4 pic/s, 9 of 21 starts bad, notes/bimodal-1208.md (private working log))
seq/s and win/s are NOT affected by the start mode (22 win/s both); pic/s, locked % and "looks better" ARE. Raw-path era
(fix3-fix8) bimodality unknown. Suspect = arms in different bring-ups AND a picture-type metric:
- fix3 vs fix4 on air (one swap per decoder, stills) (notes/fix4-on-air.md (private working log)).
- fix3 / fix6 / fix3 owner A/B (separate swaps, one fix6 arm dead) (notes/rolling-live-vs-replay.md).
- fix8 vs fix6 5.85 vs 4.30 seq/s (swaps; fix6 run1 dead): seq/s is safe, but one usable arm each.
- fix9 raw 6.00 -> radio 10.37 seq/s: safe; its "88 % locked" vs earlier locked % comes from other runs.
- ant3-test R1-R3 across rounds (R3 = a bad start, ANT2 only 4.3); compare only inside a round (notes/ant3-test-1208.md (private working log)).
- ant4-live run A vs run B, AUTO vs fixed (single segments, noise not measured) (notes/ant4-live-1208.md).
- Gain hold 0x0a 4.00 -> 3.70 vs 0x2b 8.85 -> 8.65: 4.0 is the bad-start level; whether the two arms shared a bring-up was not
  checked (each arm's own on/off toggle stays valid) (notes/gainhold-live-1208.md (private working log)).
- fix28 m7 modes vs fix26 (c0..c3): all four starts GOOD, but one start per arm, so pic/s carries start-to-start spread
  (notes/m7-speed-1208.md "Live numbers").
- fix18 stall onset on/off and fix15: different bring-ups; metric is stall timing, weak for another reason (onset spread).
Safe (one bring-up, toggled, landing verified): fix16 coast, ant23-clean, fix21 try1 (try2 never engaged), fix20 gain hold
on/off inside each arm, auto vs fixed antenna (seq/s).

---------------------------------------------------------------------------------------------------------------
## MORE UNTESTED (lower rank, from the capture / speed sweep)
- STALL: read the DMA engine regs 0x50020080..0x500200ff and RFIC/PLL lock words around a stall (notes/stall-statediff.md (private working log) Verdict #2).
- STALL: do our r32 peeks bring the stall forward? Run without peeks and log onset (notes/stall-onset-1208.md (private working log) open question).
- STALL: after an empty window, re-issue the capture when the ptr reads 0 (notes/stall-onset-1208.md (private working log) "next"). NOTE: re-arming
  the descriptor itself = fix17 FAILED and the hook re-arms per capture already; only a different mechanism is new.
- CAPTURE: set-double (second capture buffer): not built, no safe 2nd buffer address known (notes/fix13.md).
- CAPTURE: planned (details in the private working log).
- FPS: 8 ms capture window + no post-frame sleep (SlayMedia 1bcec10), judged wrong for us on paper (research/opendji-forks/SPEED-branches.md (private working log)).
- FPS: per-line dual-capture amask 0x0c (SlayMedia b4c44bb), not ported; note fix24 shows non-0x04 masks halve windows/s.
- FPS: overlap USB read with radio-side demod (needs hook protocol change) (research/fast-analog-decode-dji.md step 7).
- Raw extraction lists (every line with source): (private working folder) (helper scratch, not kept in repo).
- 2026-12-09 00:39 settlegap capture-arm wait (hook m7pick-settlegap, 072579f0): KEPT, now default. 0 stalls in 40 min vs m7pick 8 in 20 min live / 23 in 60.6 min logs; locked fps 11.8 vs 10.5, decoder counter ~6 % lower. research/settlegap-live-1208.md (private working log)
- 2026-12-09 01:34 M7 MRC antenna combine (hook m7pick-settlegap-mrc b81fb4df, daemon fix30mrc), one live ON window at mask 0x0c: 359 M cycles (~575 ms) per 245,760-pair window, 3 windows in 2 s, no stall; target was <30 M so NOT USABLE as is (soft double weights + int64 FIR); OFF path ok (16.3 seq/s at 0x0c, 24 at 0x04). A/B skipped. Needs fixed-point weights / far cheaper FIR. research/combine/m7-mrc-live-1209.md (private working log)
- 2026-12-09 01:47 AnalG3N L1C2 mute-lock (5 LK writes at bring-up, ODJI_L1C2=write opt-in in swap_daemon.sh/s2_ap_bringup.py): all 5 stock words matched on fw1600; dead third GONE (empty windows 51.8% -> 0%, no 507 ms cycle, locked frames 6.4 -> 17.7 /s); decoder counter 23.9 -> 17.8 seq/s. research/analg3n-mutelock-live-1209.md (private working log)
- 2026-12-09 02:20 AnalG3N FM click despiker (daemon fix32, set-despike on|off, default ON), live A/B/A/B 3 min each with L1C2 writes: seq/s 17.7-17.9, locked 17.6-17.7, 0 stalls, +4.1 ms demod/window (hidden by 2 workers); only ~11 samples replaced per window on this clean link, so click benefit NOT shown (no OFF counter): INCONCLUSIVE, KEPT ON. research/despike-live-1209.md (private working log)
- [2026-12-09] L1C2 mute-lock review tests (bring-up read-back 5/5, undo via ODJI_L1C2=read, 15 min soak 0 stalls, heat 42 C both) all PASS -> ODJI_L1C2=write now DEFAULT in swap_daemon.sh. Direct 5-min re-read impossible: LK console gone after AP boot, /dev/mem 'Bad address' (harmless, retryable if another read route appears). research/analg3n-mutelock-defaults-1209.md (private working log)
- 2026-12-09 M7 demod speed (research/m7-demod-speed-1209.md (private working log)): demod = 18.5 M of the 22.2 M M7 cycles, compute-bound (~90 cyc/sample, ring reads only ~19). Scalar core built -O2 (HOOK_VARIANT=fa, hook source sim/hook_m7pick_fa): bit-identical (2e9 atan cases + 25 captures host, on-target bench equal), demod 18.5 -> 16.8 M cyc, hdr->done 35.5 -> 32.6 ms, 17.8 -> 18.6 fields/s. 4-way interleaved atan: NO GAIN (spills). Not done: hand-tuned atan / threshold table.
