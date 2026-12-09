# free-visor: analog 5.8 GHz FPV on the DJI Goggles 3's own radio

A free, open-source way to receive **analog 5.8 GHz FPV video** with the radio chip that is already inside the
DJI Goggles 3 (the "Sparrow2" RF chip), as an alternative to the paid, closed "Visor Analog" plugin.

**Status: working research prototype, not a finished product.** Clean full-colour test bars are received and decoded
on one pair of goggles. No real FPV camera has been tried yet.

## Credits

This project stands on other people's open-source work. Thank you:

- **[OpenDJI](https://github.com/LAP87/OpenDJI)** by LAP87 (MIT): the receiver this is built on. Its radio add-on,
  receiver daemon and FM video decoder are the base of everything in `decoder/` and `sim/`.
- **[AnalG3N](https://codeberg.org/yi5/AnalG3N)** by yi5 (MIT): the FM click despiker and the L1C2 mute-lock bring-up words.
- **[SlayMedia's OpenDJI fork](https://github.com/SlayMedia/OpenDJI)** (MIT): the idea of FM demodulation on the radio chip itself (rewritten here).
- **[triversity](https://github.com/Twotoz/triversity)** by Twotoz (GPL-3.0-only): two-antenna combining maths, used in a parked experiment.
- **[esp-sdr-zephyr](https://github.com/cyber-murmel/esp-sdr-zephyr)** by cyber-murmel (GPL-3.0): the base of the ESP32-S3 test transmitter.
- **[tinkerglass](https://github.com/tinkerglass-org/tinkerglass)** (AGPL-3.0) and **[toolya](https://github.com/grom-labs/toolya)** by grom-labs (AGPL-3.0): debug (ADB) access to the goggles.
- Ideas only, no code copied: [AnalogAscention](https://github.com/abdukir/AnalogAscention) by abdukir,
  [kepyur](https://github.com/gilankpam/kepyur) by gilankpam,
  [DJI-Googles-3-RE-ANALOG](https://github.com/Cloud-121/DJI-Googles-3-RE-ANALOG) by Cloud-121,
  and the projects named in `notes/research/` (hacktv and ld-decode for the V-sync method, kaboom748/ESP-AnalogTV, sjunger/esp32-sdr-trx and others).
- Also used: ARM's CMSIS (Apache-2.0) cache routine in the radio add-ons, and the Zephyr RTOS (Apache-2.0) under the test transmitter.

Exact files, licences and what came from where: [`CREDITS.md`](CREDITS.md).

Written by Claude (an AI) working for an anonymous owner, on the owner's own goggles.

![Full colour test bars received on the goggles' own radio](captures/full_colour_fixed_decoder.png)

## What works today

- **Picture:** standard NTSC colour bars from a home-made 5.8 GHz test transmitter are received, locked and shown in
  correct colour (decoder reports "NTSC CLR").
- **Speed:** about 22 locked video fields per second with the newest build (daemon fix33 with "overlap": the radio
  captures the next field while the current one is still being demodulated). 10-minute runs: 21.6 and 21.9 fields/s,
  0 stalls, about 0.9 % of fields dropped as overruns (`notes/m7-overlap-1209.md`). Before: 18.5 with fix32 and the faster "fa" core, 17.8 without it. Before the mute-lock only about 6.4 per second were locked.
  99.25 % of capture windows locked in a soak run. Measured on one unit with colour bars; read it as a good hint, not a guarantee.
- **Dead third removed:** the stock radio firmware runs a 507 ms cycle and used to hear almost nothing for about a
  third of it. Five writes at bring-up (the L1C2 mute-lock, idea from AnalG3N) hold the radio in its listening state,
  and the dead third is gone: empty capture windows fell from 51.8 % to 0 %, and the goggles' temperature reading (whole degrees C) stayed the same.
- **Stalls fixed:** the radio's capture used to stop every 2 to 4 minutes. The likely cause, a timing race when arming the
  next capture, is fixed by the "settle gap" add-on, which waits up to 2 ms there. Result: 0 stalls in a 40-minute run (8 in 20 minutes
  without it); the longest clean run so far is 47 minutes. Details: `notes/stall-fix-settlegap.md`.
- **Decoder fixes:** OpenDJI's colour killer now compares the colour burst to measured noise instead of a fixed
  threshold, so real-world signals keep their colour. Plus interlace relock, vertical-interval blanking, capture-gap
  handling, FM demodulation on the radio chip itself, a worker thread, and a click despiker.
  All in `decoder/colour-fix.patch` and the `sim/` sources.
- **Faster restart:** a bring-up now takes about 15 seconds instead of 24.
- **Tools:** a live PC viewer, a goggles-side picture sender, a stall logger, offline simulator and replay of real
  radio captures.

## What does not work yet

- **Slow-lock start:** in 1 of the 5 bring-ups tried with the mute-lock the radio comes up slow (about 7 locked frames
  per second); bringing it up again fixes it. Cause unknown.
- **Picture blemishes:** a few junk lines at the top, and a colour moire when the test transmitter's audio subcarrier
  is strong (about -25 dBc; -30 dBc and weaker is clean). It comes from the goggles' side; the exact cause is not proven.
- **Two-antenna combining:** built but off by default; it only helps offline so far, the radio's processor is too slow
  for it live (`notes/combine-1208.md`).
- **Not yet shown inside the goggles' own screen** in normal use; the picture is viewed on a PC for now.
- **Untested:** a real analog FPV camera and transmitter, other goggles units, other firmware versions.

Full findings, numbers and what was tried: [`notes/history.md`](notes/history.md) and the files in `notes/`.

## Current build

| Part | Source | Notes |
|---|---|---|
| Receiver daemon **fix33** | `sim/s2_sdr_daemon_fix33.c`, `sim/build33.sh` | newest (2026-12-09): fix32 plus the overlap hint and overrun drop; overlap switched on at start by `tools/swap_daemon.sh` (`set-overlap 0` turns it off) |
| Receiver daemon **fix32** | `sim/s2_sdr_daemon_fix32.c`, `sim/fm_cvbs_demod_fix32.[ch]`, `sim/build32.sh` | fix30 plus the click despiker (`set-despike on\|off\|status`, on by default) |
| Radio add-on **m7pick + settle gap** | `sim/hook_m7pick/` + `sim/patches/03-m7pick-settle-gap-stall-fix.patch` | default (`HOOK_VARIANT=settlegap`); stall fix; fast read, fixed antenna 2 (`set-amask 0x04`), `set-m7 2` |
| Radio add-on **m7pick-ov** | `sim/hook_m7pick_ov/` | newest, with fix33 (`HOOK_VARIANT=ov`): the fa add-on plus capturing the next field during demodulation |
| Radio add-on **m7pick-fa** | `sim/hook_m7pick_fa/` | `HOOK_VARIANT=fa`: settle gap plus a faster demodulator core, same output, 18.5 instead of 17.8 fields/s |
| L1C2 mute-lock | `tools/swap_daemon.sh`, `sim/patches/04-ap-bringup-l1c2-mutelock.patch` | default; `ODJI_L1C2=read` only checks. Writes only if the five words match stock 01.00.1600 |
| Stall logger | `tools/stall_logger.sh` | logs every stall and restart; restarts on a slow start (bandaid for the slow-lock start; not yet proven live) |

Built binaries are not stored here; build them with the scripts (radio add-ons: `sim/build_hooks.sh all`, which matched our own builds byte for byte). Checked sha256 of daemons built from this source:

```
fix33  b8461fa9e4be205ae250e7691586ef753c01e508407f2298346fb748bf6c6322
fix32  66134007c3b6cdb6b25a3174fe3354dc32d9b940679d0a64a2867944c3904950
```

Going back a step: fix30 (`sim/build30.sh`), fix26 (`notes/standard-fix26.md`). fix28 with `sim/hook_m7fast/` is kept for
reference: it worked in short tests but has an open freeze after a rejected reply.
Built and host-tested, not run on the goggles: fix31 with `sim/hook_m7pick2/`. Patches 01 and 02 in `sim/patches/` are older
experiments.

## Try it yourself

You need DJI Goggles 3 on firmware 01.00.1600, debug (ADB) access, OpenDJI, and an analog 5.8 GHz source
(our ESP32-S3 test transmitter, or a real camera and transmitter).

1. Get debug (ADB) access with tinkerglass or toolya, following their own instructions.
2. Take the backups and do the full run: `notes/reproduce.md`. The newest build starts with the line below (`HOOK_VARIANT=fa ... --std fix32` is the previous one; with no
   arguments the script still starts the older fix14):

   ```
   AMASK=0x04 HOOK_VARIANT=ov tools/swap_daemon.sh --std fix33
   ```

3. Build the colour-bar test transmitter: `notes/transmitter.md` and `transmitter/README.md`.
4. Watch the picture on a PC: `tools/live_view.py` (with `tools/canvas_tx/` on the goggles), or turn one frame into
   an image with `tools/canvas2ppm.py`. Check the spectrum with `tools/fsweep.py`.

Test transmitter settings for the clean colour picture (now its defaults): `bars offset 0`, `bars fields 1`,
6 MHz peak-to-peak deviation, 40 IRE burst; goggles analog gain 17, about 3 inches apart, about -38 dBm.

Lessons learned the hard way:
- A digital frequency offset on the transmitter gave nothing; offset 0 worked at once.
- `signal_db` in `analog.status` jumps around on its own; judge by the spectrum picture instead.
- A picture without vertical sync rolls and is mis-detected as PAL.

## Safety

You can brick or damage your goggles; everything here is at your own risk. A power cycle undoes the bring-up, but:

- **Back up the `cali` and `cali_raw1` partitions first** (the stock radio agent rewrites them).
- **Never run** OpenDJI's `burn_otp_sparrow2_0.sh`, `pro_sparrow2_0.sh` or `get_upload_sparrow2_0.sh`: one-time
  fuse burns cannot be undone.
- **Never write to `/system`** (dm-verity, no recovery partition). Avoid `vendor_push.py` and the restore path of
  `safe_restore.py` unless you have reviewed them.
- **Receive only:** the goggles code blocks the radio's transmit registers (`s2_is_write_forbidden()`). The goggles'
  digital link is down while analog mode runs.
- The test transmitter does radiate on 5.8 GHz: use the lowest power and short range, and follow your local rules.

## Next steps

Most important first:

1. Find why some bring-ups come up slow, and confirm the mute-lock and stall fix on other units.
2. Try a real analog FPV camera and transmitter and measure sensitivity.
3. Show the picture on the goggles' own screen (OpenDJI's `mod_sdr_view.so`) or stream it to tinkerglass.
4. Clean up the picture: junk rows at the top, the start-up disturbance in each capture window (fix 6 only hides it),
   keeping line lock through receive gaps (`notes/research/gap-tolerant-decode.md`).
5. Find the real cause of the colour moire with audio on.
6. Offer the decoder fixes upstream to OpenDJI.
7. Smaller items: a forced-standard option in the daemon, the "slow state" (about 2 frames/s until restart),
   the OpenDJI build on other toolchains, and the transmitter console hang on a repeated `bars h2`.

## What's in this repository

```
decoder/     patches for OpenDJI's decoder, daemon and radio add-on (colour-fix.patch = fixes 1-14)
sim/         offline simulator, daemon versions fix6-14, 26, 28, 30-32, radio add-ons (hook_*),
             host tests, replay of real radio captures, patches/
tools/       PC-side scripts: live viewer, picture sender, stall logger, swap_daemon.sh, live tests
transmitter/ ESP32-S3 colour-bar test transmitter firmware
notes/       findings per topic; notes/history.md = the dated lab diary
notes/research/  unverified leads from other projects, papers and patents
captures/    pictures, bring-up log, SHA-256 sums of the radio images (DJI's images are not included)
```

## Licence

GPL-3.0-or-later for the repository as a whole (`LICENSE`). Borrowed code keeps its own notice: OpenDJI and AnalG3N
are MIT (OpenDJI's licence text is in `sim/hook_ant4/LICENSE.OpenDJI`); the three triversity-derived files are
GPL-3.0-only. Details in [`CREDITS.md`](CREDITS.md).

Not affiliated with DJI or the Visor project. DJI is a trademark of its owner. No encryption keys or DJI firmware files
are stored here, and nothing here removes copy protection.
