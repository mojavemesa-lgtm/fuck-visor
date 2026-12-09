Copied from the working log on 2026-12-09.

# Adversarial review: AnalG3N L1C2 mute-lock live result (commit 412b45e), 2026-12-09
Offline only (no adb/goggles/ESP). Reviewed: research/analg3n-mutelock-live-1209.md, (private working log) raw files in
Reviewed code: the ODJI_L1C2 block in the AnalG3N hook sources (other repo checkout):
AnalG3N (other repo checkout) sdr/s2_rf_switch.sh:367-391 and sdr/s2_ap_hook.c:492-527, daemon sim/s2_sdr_daemon_fix30.c.

## Verdict: KEEP opt-in (ODJI_L1C2=write) pending tests T1-T4 below; then make it the default.
I tried to break the win and could not. The picture gain is real by every per-window number in the raw data. What is NOT shown
yet: long-run stall rate vs settlegap, heat, and that nothing else on the goggles minds the scan being locked.

## 1. Is "locked 17.7/s" a real picture? YES (strong evidence; no image-level metric, so owner's eyes still wanted)
- "locked" = `g_rad_ok`, +1 when a window yields >= 20 new H-syncs (fix30.c:1750). A low bar on its own, so I checked the
  per-window `hsync` column (0..100, 100 = >= 160 H-syncs in the 16 ms window, fix30.c:1758) in the CSVs:
  - wr.wintime.csv: picture windows hsync p10/p50/p90 = 100/100/100, 97 % at the cap; class 2 (picture) 3630 of 3759.
  - base.wintime.csv: picture windows hsync p50 34.5; the locked ones p10 73, p50 100.
  So the new locked windows carry a FULL line-rate sync train, at least as clean as the old good windows. Noise does not do that.
- Empty = a 16-byte reply with no baseband (wintime_report.py class 0; settlegap-fps-1209.md:18-19: M7 sends no baseband when
  rms_x10 < 80). The 0 % comes from the receiver delivering signal, not from hiding: wr rms_x10 p10/p50/p90 = 17518/17621/17723
  (every window full strength), class 0 = 2 of 3759, `rising edges found: 0` (wr.wintime.txt). Nothing in the daemon skips or
  re-labels windows (hold 0, pick 0 in both runs).
- Picture-gap check (gap between consecutive locked windows): base p99 447 ms, 381 gaps > 250 ms; wr p99 106 ms, 14 gaps > 250 ms.
  This is the "dead third" really gone, seen from the picture side.
- Finding (info, explains the 10x rms): base cycles through 3 receiver phases (gain_b3 byte, notes/ant4-auto-1208.md (private working log):35):
  0x0a = 1249 windows, rms 1681, 1210 locked; 0x2b = 1283 windows, rms 16792 but only 62 locked (hsync p50 1); 0xec = 2967 windows,
  empty. With the writes every window is 0x2b and locks. So the lock holds the receiver in the phase that used to be strong but
  unusable, and it is now usable. The level is 10x (20 dB) above the old picture phase.
  SHOULD-FIX (T3): the lock keeps one gain phase; at -38 dB on the bench that is fine, but nobody tested a much stronger
  (ESP very close / higher power) or weaker signal. Test: step ESP gain low..max with the writes, log locked/s, hsync, rms.

## 2. Like with like? YES, mostly. No confound found that explains the gain.
- Same daemon settings in both CSVs: amask 4 (all rows), hold 0, pick 0, a4_act 0, presend ~100 %, gain_ok 1.
- Both runs follow a fresh bring-up (read at 01:42 -> base 01:43:11-01:46:06; write at 01:46:25 -> wr 01:47:07-01:50:03);
  215 s vs 211 s; same fps.sh 18 x 10 s; ESP untouched (report).
- sig in base.fps jumps -38/-59/-87/-89: that is the phase cycle sampled at random times, not a weaker transmitter; wr is -38
  every sample.
- phase_src 2 -> 0 is an effect (no gate left to fit), not a setup difference.
- Left over (NIT): single A then B, no A again after B (drift not excluded, but a 3x change does not come from drift).
  Fix: next session run read-B-read (or A/B/A) in the same sitting.

## 3. Were the writes right for fw1600? YES (address, value, order identical to AnalG3N); two gaps
- Read words (dw_a600.txt lines for 0x7302a710/790/860/870/890): 1a12ea4f, ea4f1012 98261a10, faf1fbb2, d10fb00e = AnalG3N's
  stock list (s2_ap_hook.c:507-511). Written values and order a710, a798, a79c, a860, a890 = s2_rf_switch.sh:384-388 exactly.
- Guard is STRICTER than AnalG3N (all 5 words vs their 1 word at a860). AnalG3N also nests it inside the band-4 match and
  the e3t_zv902 product check (s2_rf_switch.sh:370-371); ours sits outside the band-4 `if` (s2_ap_bringup.py:706 vs 713).
  The 5-word match covers it. NIT.
- Note: AnalG3N marks this patch fw 01.00.1400 (`TARGET_G3_1400`, s2_ap_hook.c:492,500). Byte-identical words on 1600 make
  a moved routine unlikely but it is still a 1400 patch on 1600, validated only by behaviour.
- SHOULD-FIX: no read-back AFTER the writes. dw_a600.txt and dw_a600_w.txt are byte-identical (md5 09c58c29...) because the
  dump at :716 is taken before the writes. Proof the writes landed is the behaviour only. Fix: after :724, `dw` each of the
  5 words, print MATCH/DIFF, print "L1C2 write NOT verified" loudly on any DIFF.
- NIT: the guard uses substring `w in _got[a]` on raw LK output (:719-722); parse the word after "0x<addr>:" instead.
- Not written (same as AnalG3N's shell): 0x7302a87c (hold_slot, stock 9819d00f in the dump). Their hook says hold_slot=0 still
  lets slot switching through during CMD_TUNE_5G ("5 ms re-sync glitch", s2_ap_hook.c:493-496). The wr data shows only 28
  non-locked windows in 211 s, not periodic, so it is not costing anything visible now. Leave it.
  (s2_ap_bringup.py:12-15, :138), and the writes are volatile RAM. UNVERIFIED by measurement: no read-mode bring-up was run
  after a write bring-up. Test T4 below (30 s).

## 4. Risk
- What the code does (AnalG3N comments, not our own disassembly): the 5 instructions in the L1C2 idle-scan routine force
  rx_state = 2 (continuous 5.8 GHz RX) on the "unlinked" paths. While patched, the radio no longer runs its idle scan,
  so a DJI digital link (air unit pairing/search) should be assumed DEAD until the next bring-up or power cycle. AnalG3N's own
  hook restores the stock words "for digital O4 mode" (s2_ap_hook.c:496). Severity: NIT for this project (digital is already
  replaced by the hook), but say it in the switch's help text.
- Heat/power: the receiver is now on 100 % instead of ~2/3, and the daemon decodes 17.7 instead of 6.4 pictures/s with
  35 ms USB transfers back to back. No temperature data exists in the raw files. SHOULD-FIX (T2).
- Auto-shutdown: nothing found in notes/research about what drives the goggles' auto-off. The lock makes the receiver see the
  test signal MORE, so if auto-off depends on signal, it should get better, not worse; if it depends on DJI link state, it is
  unchanged (there was never a DJI link). UNVERIFIED; T2 covers it by watching.
- Soak length: 10 min with 0 stalls. Against the old rate 0.40/min, P(0 in 10 min) = e^-4 = 1.8 %, so it does rule out a return
  to the OLD stall rate. It does NOT show parity with settlegap (0 in 71 min): that needs about 70 min with 0 stalls. The load
  is new too (full-picture USB transfers back to back), so a new stall mode is possible. SHOULD-FIX (T1).
- Pre-existing, not caused by the writes: 11 waits of req->hdr > 150 ms per ~213 s in BOTH runs (base 172..673 ms, wr 263..841 ms;
  CSV column req_hdr_us). With the dead third gone these are now the biggest visible hiccups (~3/min, up to 0.84 s).
  The next thing to chase, not a reason to revert.
- Race while patching: a798/a79c rewrite one 32-bit Thumb instruction across two `mw`s; mid-way it decodes as
  mov.w sl, #0x00100010. Writes happen in LK before the stock AP boot trigger (:729-736), same spot as AnalG3N, so most likely
  nothing is executing it. NIT.

## 5. Did decoder seq/s 23.9 -> 17.8 hide a real loss? NO. The settlegap counter effect applies, more strongly.
- seq = frames SHOWN, including holdover snow redraws of the last picture (settlegap-fps-1209.md:20-22; fix30 holdover
  :1106-1148). Base: 23.9 shown vs 6.4 locked = ~17.5/s were snow/redraws (base empties have rms p50 54 >= 50, so they are shown).
  wr: 17.8 shown vs 17.7 locked = nearly every shown frame is a new picture.
- Window rate fell 25.6 -> 17.8/s because each window now carries a full picture (hdr->done p50 136 us -> 35.5 ms).
  Captured locked time 6.4 x 16 ms = 102 ms/s -> 17.7 x 16 ms = 283 ms/s.
- SHOULD-FIX (the owner's viewer): live_view.py:184-185 prints "decoder %.1f fps" from seq, so the owner will SEE a lower number
  (24 -> 18) for a better picture. Fix: add locked/s (demod_radio_locked delta from analog.status) to that status line, or rename
  "decoder" to "shown".

## Report errors (NIT)
- Soak clock printed "02:50..02:01"; soak10.fps runs 01:50:24 -> 02:00:55.
- "decoder seq/s ... still > 15": the minimum 10 s slice is 15.0 (soak) / 16.2, true but on the edge.

## Tests that settle it (all short, next goggles session)
- T1 (SHOULD-FIX): 70 min soak with the writes, stall_logger running; pass = 0 stalls (parity with settlegap).
- T2 (SHOULD-FIX): during T1 log thermal zones every 60 s (`cat /sys/class/thermal/thermal_zone*/temp`), plus the same 15 min
  without writes; pass = within a few degrees F and no auto-off.
- T3 (SHOULD-FIX): ESP gain steps low..max with writes; pass = locked/s and hsync stay up, no clipping collapse.
- T4 (undo proof, 1 bring-up): after the undo swap run `ODJI_L1C2=read`; pass = all 5 MATCH stock.
- Code (SHOULD-FIX): read-back after write; viewer shows locked/s.

Reused/Adapted/New: Reused wintime_report.py definitions, settlegap-fps-1209.md counter definitions, fix30 source as is.
Adapted: none. New: per-window CSV checks (hsync/class/gain_b3/rms split, locked-gap, req->hdr waits) run inline with python3 -I.
