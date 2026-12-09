Copied from the working log on 2026-12-09.

# Slow state (2 fps, demod_radio_frames frozen, signal_db -31, ~600 ms pass) - code reading 2026-12-08
CORRECTION 2026-12-08 (research/adversarial-stall-1208.md (private working log) section 4): fix15 WAS built and soaked (notes/radio-gate.md:95-96, notes/fix15_soak.txt (private working log)): it stayed on the radio path and still stalled 4/4 at daemon uptime ~59-232 s (the DMA write-pointer stall), so "raw-path fallback CAUSES the slow state" is refuted. "No fix15 built" / "fix15, NOT built" below are outdated.
VERDICT: NOT PROVEN (code reading only, nothing run). The daemon is NOT hung: it fell OUT of the radio path into the raw unlocked path, and in that path every
[OLD as of 2026-12-08: now fix15 WAS built and soaked: stayed on the radio path, still stalled 4/4 at 59-232 s uptime; raw-path-fallba..., fix #51] capture waits for the hook's 500 ms timeout. Why the radio side then never delivers is not visible in the code (hardware/radio state). No fix15 built (see "Fix").

## Chain (fix14 sources; hook = OpenDJI branch onradio-demod, sdr/s2_ap_hook.c)
1. Radio path is only used while in holdover: sim/s2_sdr_daemon_fix14.c:2207-2215
   `in_holdover = ever_had_cvbs && (t_now - last_cvbs_us) <= HOLDOVER_TOTAL_US (1.5 s, :131)`; `use_radio = g_radio_demod && in_holdover`.
   last_cvbs_us only moves when a frame reports cvbs_ok (:1365-1366). One 1.5 s stretch without a locked frame (dead third, ESP gap, anything) and
   use_radio is 0 for good: radio demod is never used for the FIRST lock ("first lock always via the raw path", :2214).
2. => demod_radio_frames frozen: g_rad_n is bumped only inside process_radio_frame (:1254), which only runs when job.radio (:1351). Status still says
   demod=radio and no fallback reason (slow_state_0246.txt) because g_radio_demod stays 1; so it is NOT the cmd-error/bad-reply fallback (:2237-2241, :2266).
3. => raw path: CMD_IQ_CAPTURE a3=0xffff (no WAIT_ACTIVE, :2218) handled by process_iq_frame (:892). Locks only if rms_x10>=80 and >=20 new hsyncs (:967-975).
4. => ~600 ms pass: hook s2_ap_hook.c:836 calls run_iq_capture(..., timeout_ms=500); run_iq_capture_once (:~560-600) polls the DMA write pointer
   `base+0x5c` once per VTASK_DELAY(1) until it reaches IQ_DUMP_DST+len, else gives up after 500 iterations, freezes the DMA and STILL sends the full
   len bytes (:836-837, no error status). 500 ms wait + ~77-100 ms USB readout (timing.txt payload) = ~580-600 ms. Healthy radio passes are ~60 ms
   (timing.txt: period=59817). The 3000 ms daemon timeout (s2_cmd) is never reached, so no daemon-side error is raised.
5. => signal_db -31: raw-path value. dbm = -112 + 20log10(rms_x10+1) - 10 (:982) from the (stale or partial) buffer; -31 is the same strong-signal level
   seen as the "high" gate level in notes/gain_step2.txt (private working log) (-32..-38), constant because a frozen/stale DMA buffer has constant rms and an FM carrier has
   constant envelope. gain_step1.txt (the earlier slow state): -31 at gain -4/+6 too = buffer content not following the radio.
   All three facts fit one state: radio DMA not delivering fresh data (pointer never reaches len), daemon unlocked in raw path.
6. Cause of the stall: NOT in the daemon or hook source I can see. The hook re-arms the dump registers on every capture (:540-560), so a stall that survives
   re-arming means the L1C/RXDFE is not producing samples (dead/idle phase stuck, or the hook's capture window never opens). tools/swap_daemon.sh does
   BOTH daemon restart AND s2_ap_bringup.py (hook re-push + radio re-init, line 13): it is untested which half clears it.

## Ruled out (2 theories, then stop rule)
- Demod state poisoned (NaN / stuck adaptive levels in g_dm[0], shared between raw and radio slot 0): fm_cvbs_demod_fix9.c:512-530 levels re-track in ~ms
  (0.03/0.00003 per sample), fm_cvbs_discontinuity (:102) resets sync/line state every window, no division that can yield NaN from int samples. Not it.
- 32-bit tick/counter wrap at minutes of uptime: daemon uses now_us() u64 and u32 counters far from wrap (frames 5793 at 483 s; hsync_count diff-based);
  hook capture path uses no tick compare (XTASK_GET_TICK only in bench/log/info, :329,441,739,779,856). 2^32 us = 71 min anyway, slow state came at 6-8 min.
- Reply timeout fallback / bad-reply / result slot never re-armed: status shows demod=radio, no demod_fallback_reason; wrap of seq ring not involved
  (canvas seq advances 2/s = daemon alive and rendering).

## Next route (needs the goggles; main chat holds them)
A. Next time it sticks, BEFORE any restart: `adb shell cat <state file on the goggles> (written every 20 windows = ~12 s in slow state). Prediction:
   hdr_wait ~ 500000 us, period ~600000, reply_bytes ~1.97 MB (raw), presend_used low. That proves steps 4-5.
B. Then restart ONLY the daemon (adb shell pkill -x s2_sdr_daemon, start it again, no bring-up). If still 2 fps -> radio/hook state, not our daemon.
   Then run only `python3 sdr/s2_ap_bringup.py --onradio` with daemon stopped. Tells which half clears it.
C. Read-only probe in the stuck state: r32 of the dump pointer (base+0x5c, base from L1C_DUMP_BASE_PTR) twice 100 ms apart: static = DMA not running.
D. Daemon-side mitigation candidate (fix15, NOT built, unproven cause): detect hdr_wait >= 400 ms on 3 consecutive captures (g_t_hdr - g_t_rx0 already
   measured, :442) and re-run the hook re-arm (bring-up is host side; the daemon can only retry `tune` + CMD_RESTORE_DIGITAL then re-set 5584). Without step B/C
   result a binary would be a guess; also make the first-lock path faster: allow radio demod when not in holdover (it is faster, 60 ms vs raw) if
   raw lock keeps failing, as a test of whether the DMA stall is raw-specific (raw uses CMD_IQ_CAPTURE, radio uses CMD_FM_DEMOD; both end in run_iq_capture).
Reused/Adapted/New: Reused: notes (radio-gate, slow_state_0246, gain_step1/2, timing.txt format), fix14 + hook sources. New: this analysis only.
Files made: notes/slow-state.md (private working log) - this report - kept
