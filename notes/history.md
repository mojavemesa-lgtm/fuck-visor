# Project history (lab diary)

This is the dated, step-by-step record that used to fill the README, kept word for word so nothing is lost.
Newest entries first. The README has the short, current summary.

## Recorded standard (2026-12-09)
Changes since the 2026-12-08 standard below (daemon **fix32** = fix30 plus the click despiker; add-on **m7pick** unchanged):
- **fix32** (`sim/s2_sdr_daemon_fix32.c`, `sim/fm_cvbs_demod_fix32.[ch]`, `sim/build32.sh`): an FM click despiker taken from the MIT-licensed AnalG3N project (see `CREDITS.md`), on by default, `set-despike on|off|status`. No frame-rate cost on the goggles; on a strong signal the effect is not measurable; on recorded captures the host replay (`sim/despike/`) removed about 48 % of clicks. Daemon sha256 (built from this source, checked) `66134007c3b6cdb6b25a3174fe3354dc32d9b940679d0a64a2867944c3904950`; binaries are not stored here.
- **L1C2 mute-lock** (default in `tools/swap_daemon.sh`; `ODJI_L1C2=read` = check only): five writes at bring-up hold the radio's idle-scan state, from the AnalG3N project. The bring-up first reads the five words back and writes only if all match firmware 01.00.1600 stock. Patch against OpenDJI's bring-up script: `sim/patches/04-ap-bringup-l1c2-mutelock.patch`. Effect on one unit: the dead third is gone, locked frames about 12/s to about 18/s, no stalls in a 15-minute soak, no change in heat. In about 1 of 5 write bring-ups the radio came up in the slow-lock state (about 7 locked/s); a repeat bring-up fixed it. One unit, short soak: not a general proof.
- **Stall logger** (`tools/stall_logger.sh`): now also reads the capture head and DMA state at a stall, restarts itself outside the calling session, and retries a failed bring-up with a pause (guard).
- Two-antenna combining (MRC) on the radio chip was tried and parked: it needs far more time than the receive window allows, estimated gain about 0.3 dB. Its code is not part of this repository.

## Recorded standard (2026-12-08 10:00)
What runs now: daemon **fix30** (fix28 fast read plus the antenna-pair pick) with the radio add-on **m7pick**, fixed antenna 2
(`set-amask 0x04`; `AMASK=0` = automatic), fast read on (`set-m7 2`), pair pick `pre`. The stall logger runs alongside.
Sources: `sim/s2_sdr_daemon_fix30.c`, `sim/build30.sh`, `sim/hook_m7pick/`. Daemon sha256 (built from this source, checked) `e0dc7b7f53db123c7b14226fef046ea5694f7e37c3593e17fe88481c62cdd08a`;
add-on `5a6e096508f9da2f3f40b1024da845362464c0bc0cfa40f1d7407399983a795b`. Built binaries are not stored here; build them with the scripts.
Going back one step: fix28 (`sim/s2_sdr_daemon_fix28.c`, `sim/build28.sh`, add-on `sim/hook_m7fast/`), then fix26 (older section below).

Measured today (all on antenna 2, colour bars; small samples, so read them as hints):
- fix26 to fix28 fast read: radio windows per second 21 to 25 (+18 %), header-to-end 46.5 to 36.5 ms, pictures per second never worse (`notes/m7-speed-1208.md`).
- fix30 vs fix28, good starts pooled: fix28 10.27 pictures/s (n=4 starts), fix30 9.76 (n=3). About 5 % apart; NOT settled, probably noise. About 6 good starts per build would be needed. Bad starts: 4.10 vs 4.15 (equal). Fix30 stays on because the result was inconclusive, not because it is proven better (`notes/pairpick-1208.md`).
- Antenna pairs on fix30 lose to antenna 2 alone: pair 0x0c 7.82 pictures/s, pair 0x03 5.98 (pairs use the slow read, about +11 ms per window).
- Good start vs bad start: after some starts the strong windows give a picture only 3-6 % of the time (good starts 70-99 %). Timing, decoder lock and the settings we log were ruled out. One live run (n=1) suggests the samples are already degraded after that boot and the radio's own demodulator makes it worse. Needs a second run (`notes/research/goodbad-start-1208.md`).
- Gain byte: the gain table is at 0x71216180, 88 records of 0x38 bytes, gain byte at +0x27. No code that writes or reads it was found in the first radio program chunk; the second chunk is still unread (`notes/research/gain-byte-writer-1208.md`).
- Stall snapshot: in 2 stalls (n=2) the seven status registers 0x50020004..0x5002001c read exactly the same as when healthy, so they do not show the stall.

Built and tested offline only, NEVER run on the goggles:
- **fix31 + m7pick2** (`sim/s2_sdr_daemon_fix31.c`, `sim/build31.sh`, `sim/hook_m7pick2/`): fast read for antenna pairs. Same output as before on all 80 saved captures, in host tests and in an emulated radio core. The speed gain (about 8.7 ms per window for pair 0x0c) is only argued, not measured.
- **Patch 01** quick decoder-only restart (about 5 s) and **patch 02** dead-window skip, off by default (`sim/patches/`, `notes/cheapfix-patches-1208.md`). Host-tested only.

Bandaids, not fixes: `tools/stall_logger.sh` restarts the daemon when the rate stalls, and also on a slow start.
Unsolved: the root cause of the stall at 2-4 minutes (unknown); the radio's dead third (about 24 % dead time in the 507 ms cycle); live switching across all four antennas; combining two antennas; after a fallback, sending `set-m7 2` again froze the frames (not traced).
Older detail: `notes/standard-fix26.md`.

## Status (2026-12-08, newest on-air results 2026-12-07 23:25 to 2026-12-08 01:00)
CLEAN FULL COLOUR received (19:17): a home-made ESP32-S3 test transmitter sends standard-style NTSC colour bars at
5584 MHz, and the goggles' internal radio, driven by OpenDJI with our decoder fix (`decoder/colour-fix.patch`), shows
them stable, in colour, in the correct bar order. Decoder status: "NTSC CLR". Remaining blemish: a few junk lines at the
top (the vertical-interval lines are displayed). Later that evening the transmitter was made to look like a real camera + VTX
(interlaced 262.5-line fields, 6/6/6 vertical interval, 6.5 MHz audio subcarrier) and the decoder got three more fixes (interlace relock, vertical-interval blanking,
capture-gap handling). On air that gives near full-screen correct colour bars with audio off, but NOT yet a clean picture: junk rows and a displaced band remain
(last fix, "fix 4", only had a first short on-air look), and audio at the real-VTX level (-25 dBc) gives a diagonal colour moire, which measurements
were first blamed on the goggles' own receive chain, but that verdict was withdrawn (the I/Q dumps behind it held no video); the cause is UNPROVEN. No real FPV camera/VTX has been tried yet; one unit, one firmware.

**Newest (2026-12-08 about 01:00 to 02:50): standard = fix 14 + `set-gate 0` + fixed antenna.** About 20 canvas updates/s with colour bars against 11.6 for fix 11 (measured once, three settings changed together; updates are not all locked frames). `decoder/colour-fix.patch` now holds fixes 1-14. None of these removed the radio's dead third: two start-up code patches (one had no effect, one killed the radio until a normal bring-up; `decoder/gate-tests/`, tested, did not help), changing the radio's gain bytes (no effect), retuning (no effect). All four receive chains go dead together, and the cycle runs with our daemon stopped. Known open glitch: a "slow state" of about 2 updates/s, cleared by restarting. Details: `notes/radio-gate.md`.

**Earlier (2026-12-07 23:25 to 2026-12-08 about 01:00): standard build = fix 11, and the radio's 507 ms listen cycle.** `decoder/colour-fix.patch` now holds fixes 1-11 (two demod/render worker threads on top of fix 9's on-radio demod, plus `decoder/onradio-hook.patch`). On air with bars: the rate stayed about 9.7-10 sequences/s (the limit is the radio's hand-over per window, not the decoder), but the share of radio frames that lock rose from 74 % to 87-89 % and the picture looked smoother watched live, so it became the standard. Fixes 12-14 (optional commands only): `set-gate 0` gives more but partial windows (about 16-17 refreshes/s, less video per second, worse lock; proves the receiver is gated), `gate-scan` MEASURED the receiver's cycle live: **507 ms period, three parts of about 169 ms (dead / weak / strong)**, steady; the thirds are not antenna switching (both antennas move together) and may be receiver gain states (argued, not yet measured); `r32`/`w32` read/write radio data memory (a slot-flag flip changed nothing). A start-up patch inspired by a public RE repo (credited below) did not remove the cycle on our unit. `set-phase`, `mem-survey` are host-tested only. Details, data and the plan: `notes/radio-gate.md`, `notes/decoder-fixes-11-to-14.md`. Still no real analog camera/VTX tried; one unit, one firmware.

**Newest on-air result (about 22:50-23:00): frame rate.** The standard build was then fix 9 (`decoder/colour-fix.patch` + `decoder/onradio-hook.patch`): the radio's own M7 core does the FM demodulation (opt-in `set-demod radio`). Measured on air with colour bars: 10.37 decoder sequences/s vs 6.00 with raw I/Q (fix 6: 4.30), 88 % of radio frames locked, colour locked; a 57 s run averaged 9.41 seq/s, and a fast goggles-side canvas sender (`tools/canvas_tx/`, LZ4) plus `tools/live_view.py` showed up to 11.9 fps in a PC window (a peak, not the average). The earlier 3-4 fps was mostly the viewer. Experimental fix 10 reached 10.1 seq/s (pre-send) and 20.1 seq/s with a half-size window, but half the video per second, so that doubling is not a real doubling. Fix 7 (async USB prefetch) does NOT work on this device. Fix 6 (skip 5.4 ms of every window) is a BANDAID for an unexplained start-up disturbance. Notes: `notes/decoder-fixes-5-to-10.md`, `notes/frame-rate.md`.

![Full colour, standard signal, fixed decoder](../captures/full_colour_fixed_decoder.png)

Two things made it work:
- Transmitter: a standard-style vertical interval (equalising + broad pulses), standard 40 IRE colour burst, 6 MHz p-p deviation.
  Result with the stock decoder: clean and stable, but black and white.
- Receiver: OpenDJI's colour killer used a fixed burst threshold (0.011) that a real radio chain falls below; on air the
  burst measured about 40-100 % of ideal. The fix compares the burst to measured noise instead, adds hysteresis and a
  higher chroma gain limit, and clears the colour lock when sync is lost (that last one is a plain bug fix). Details and
  sim proof: `notes/decoder-colour-fix.md`. Proven in the simulator first, then on air.

Newest pictures (interlaced, with the later decoder fixes):

![Interlaced, audio off, fix 3 decoder](../captures/interlace_fix3_audio_off.png)

![Audio level -45/-35/-30/-25 dBc: moire at -25](../captures/audio_level_bisect_moire.png)

![Fix 4, audio off](../captures/fix4_audio_off.png)

![Fix 4, audio -25 dBc: moire](../captures/fix4_audio_m25dbc_moire.png)

![Standard signal, stock decoder: stable but black and white](../captures/standard_signal_bw.png)

Earlier steps, same evening:
1. 18:36 first picture: grey bars, rolling, decoder said "PAL BW" (the test signal had no vertical sync).
2. 18:49 V-sync added to the transmitter (262-line fields by swapping two sample banks): decoder says "NTSC BW", picture still tears.
3. 19:02 FM deviation 6 MHz + colour burst 80 IRE (advice from the offline simulator in `sim/`): picture stable, bottom third in real colour.
4. 19:02 deviation 5 MHz + burst 110 IRE: whole screen in colour, but noisy, shifted and with wrong hues.
5. 19:09 standard vertical interval + 40 IRE burst: clean, stable, black and white.
6. 19:17 decoder fix: clean full colour (top picture).
7. About 20:00-20:25 transmitter made interlaced with 6/6/6 vertical interval and 6.5 MHz audio; decoder fixes 2 and 3 (field relock, blanked vertical-interval lines, line count reset per capture window): best colour yet with audio off; audio -25 dBc gives colour moire.
8. About 20:48 goggles used as a spectrum analyser (`notes/goggles-as-analyser.md`): first reading: the moire beat is flat against audio level, so it comes from the goggles chain. CORRECTED about 21:00: those dumps held no video; a re-measurement with video (`notes/run11-moire-with-video.md`) shows the 6.5 MHz line scales with the audio setting but the 2.92 MHz beat in the demodulated video does not. Cause UNPROVEN. A harmonic-trick simulation (`sim/harm_sim.c`) finds nothing diagonal.
9. About 20:50 decoder fix 4 (H-sync re-phase after capture gaps), sim 33 to 0 junk windows.
10. About 21:00 on-air A/B of fix 3 vs fix 4 (5 still snapshots each, audio off and -25 dBc): colour held about equally (3-4 of 5 snaps); fix 4 looked no better, with more junk rows in these stills, so fix 3 was left running. This verdict is weak: it was judged by eye (by Claude, from a few stills, with the received level swinging -33 to -87 dBm), and a live moving picture can look quite different. The patch in `decoder/` is now fix 9 (includes fix 4).
11. About 21:30-23:00 rolling-picture cause found (false V-sync inside a receiver disturbance, fix 5), fix 6 BANDAID, fix 7 failed, fix 8 worker thread, fix 9 on-radio demod (the standard), viewer speed-up, fix 10 experimental. See `notes/decoder-fixes-5-to-10.md`.
12. About 23:25-23:56 fix 11 (two workers) made the standard; fix 12 `set-gate` live test: partial windows, kept as an option.
13. About 00:00-00:30 (2026-12-08) fix 13 `gate-scan`: measured 507 ms radio cycle (169 off/169 low/169 high); fix 14 `r32`/`w32`; radio-gate research and plan (`notes/radio-gate.md`).
14. About 01:00-02:50 start-up patch, gain, antenna and retune tests against the dead third (none helped); fix 14 + gate 0 + fixed antenna made the standard.

![Earlier: full-screen colour by overdriving the burst, dev 5 MHz, burst 110 IRE](../captures/colour_full_dev5_burst110.png)

![Stable, partial colour, dev 6 MHz, burst 80 IRE](../captures/colour_dev6_burst80.png)

![V-sync added, NTSC detected, no colour yet](../captures/vsync_ntsc_bw.png)

![First picture: grey bars received at 5584 MHz](../captures/first_picture_5584.png)

Spectrum view at the same tune with the transmitter off:

![No signal](../captures/spectrum_5584_tx_off.png)

Transmitter settings for the clean colour picture (ESP32-S3 shell, these are now the defaults): `bars offset 0`,
`bars fields 1`, deviation 6 MHz p-p, burst 40 IRE; goggles analog gain 17, about 3 inches apart, about -38 dBm.

## Findings 2026-12-08: the dead third, the stall, antennas (tried vs untested)

**Dead third.** The stock radio firmware runs a free 507 ms cycle (gain state byte 0x0a -> 0x2b -> 0xec). In the 0xec phase
the receiver hears almost nothing: the RX power registers 0x52041018/1c drop about 10,000x while channel, antenna, gain-record
and RXDFE config words stay the same. Truly dead time is about 105-145 ms per cycle; the rest of 0xec still gives pictures.
- It is not the goggles transmitting: the public FCC SAR filing shows only two 0.5 ms TX bursts per 10.13 ms frame.
- ANT2 and ANT3 are both 82-86 % empty in 0xec. ANT0/ANT1 and combined masks are not tested yet (our first try never
  reached the radio). ANT2 (mask 0x04) is our standard (about 7.6-7.9 picture windows/s).
  A fork's report that ANT3 avoids the gap did not reproduce here.
- Tried, no help: holding the gain table on one step (the byte is a phase marker, pictures/s unchanged); skipping requests
  in the dead phase (-23 %, live time per cycle is fixed); retune pokes; a scan-slot flag flip; a NOP/early return in the
  bring-up code (the latter killed the radio until restored); coasting decoder lock through gaps (neutral).
- Untested, ranked: check whether the cycle edges are whole multiples of a 5.634 ms or 10.13 ms frame (offline, from logs);
  a line-addressed frame store that shows the last good line per row; a link-context gain lock with RMS feedback
  (byte +0x11 of the link block, as one fork does); a wideband capture during 0xec with a carrier on (did the LO move or
  is the input muted?); compare bring-up image sets with another group whose cycle is 525 ms; find the 507 ms timer in
  a radio code dump.

**Stall.** After about 106-249 s of capturing (not constant; one run ran 446 s clean) the RX-dump DMA write pointer
0x5002005c drops to 0 and stays there; nothing else in the watched registers changes, and the first change lands at the
first capture after an empty window in the dead phase. The radio still answers. Only a full bring-up cures it
(`tools/swap_daemon.sh`-style, about 45 s).
- Tried, no help: re-arming the DMA, re-tune, bandwidth change and RESTORE_DIGITAL from inside the daemon (0 recoveries in
  594 s; the hook already re-arms the descriptor per capture); resending settings; daemon-only restart (loses the AP hook).
  Ruled out: USB hang, read flooding, the extra re-arm flag.
- Untested, ranked: run the full radio restart on the goggles themselves when the pointer reads 0 (no PC round trip);
  find what feeds the DMA rather than the pointer; let the hook report a DMA-start timeout as an error; avoid requesting
  a capture right after an empty window in the dead phase.

