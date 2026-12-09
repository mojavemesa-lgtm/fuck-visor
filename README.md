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
- **[tinkerglass](https://github.com/tinkerglass-org/tinkerglass)** (AGPL-3.0) and **[toolya](https://github.com/grom-labs/toolya)** by grom-labs (GPL-3.0): debug (ADB) access to the goggles.
- Ideas only, no code copied: [AnalogAscention](https://github.com/abdukir/AnalogAscention) by abdukir,
  [kepyur](https://github.com/gilankpam/kepyur) by gilankpam,
  [DJI-Googles-3-RE-ANALOG](https://github.com/Cloud-121/DJI-Googles-3-RE-ANALOG) by Cloud-121,
  and the projects named in `notes/research/` (hacktv and ld-decode for the V-sync method, kaboom748/ESP-AnalogTV, sjunger/esp32-sdr-trx and others).

Exact files, licences and what came from where: [`CREDITS.md`](CREDITS.md).

Written by Claude (an AI) working for an anonymous owner, on the owner's own goggles.

![Full colour test bars received on the goggles' own radio](captures/full_colour_fixed_decoder.png)

## What works today

- **Picture:** standard NTSC colour bars from a home-made 5.8 GHz test transmitter are received, locked and shown in
  correct colour (decoder reports "NTSC CLR").
- **Speed:** about 18 locked frames per second with the current build (daemon fix32 plus the L1C2 mute-lock), up from
  about 12. Measured on one unit with colour bars; read it as a good hint, not a guarantee.
- **Dead third removed:** the stock radio firmware runs a 507 ms cycle and used to hear almost nothing for about a
  third of it. Five writes at bring-up (the L1C2 mute-lock, idea from AnalG3N) hold the radio in its listening state,
  and the dead third is gone, with no extra heat.
- **Stalls fixed:** the radio's capture used to stop every 2 to 4 minutes. The likely cause, a timing race when arming the
  next capture, is fixed by the "settle gap" add-on, which waits up to 2 ms there. Result: 0 stalls in a 40-minute run (8 in 20 minutes
  without it), then one bring-up ran 47 minutes clean. Details: `notes/stall-fix-settlegap.md`.
- **Decoder fixes:** OpenDJI's colour killer now compares the colour burst to measured noise instead of a fixed
  threshold, so real-world signals keep their colour. Plus interlace relock, vertical-interval blanking, capture-gap
  handling, FM demodulation on the radio chip itself, two worker threads, and a click despiker.
  All in `decoder/colour-fix.patch` and the `sim/` sources.
- **Tools:** a live PC viewer, a goggles-side picture sender, a stall logger, offline simulator and replay of real
  radio captures.

## What does not work yet

- **Slow-lock start:** in about 1 of 5 bring-ups with the mute-lock the radio comes up slow (about 7 locked frames
  per second); bringing it up again fixes it. Cause unknown.
- **Picture blemishes:** a few junk lines at the top, and a colour moire when the test transmitter adds audio at the
  level a real camera transmitter uses. The cause of the moire is not proven.
- **Not yet shown inside the goggles' own screen** in normal use; the picture is viewed on a PC for now.
- **Untested:** a real analog FPV camera and transmitter, other goggles units, other firmware versions.

Full findings, numbers and what was tried: [`notes/history.md`](notes/history.md) and the files in `notes/`.

## Current build

| Part | Source | Notes |
|---|---|---|
| Receiver daemon **fix32** | `sim/s2_sdr_daemon_fix32.c`, `sim/fm_cvbs_demod_fix32.[ch]`, `sim/build32.sh` | fix30 plus the click despiker (`set-despike on\|off\|status`, on by default) |
| Radio add-on **m7pick + settle gap** | `sim/hook_m7pick/` + `sim/patches/03-m7pick-settle-gap-stall-fix.patch` | stall fix; fast read, fixed antenna 2 (`set-amask 0x04`), `set-m7 2` |
| L1C2 mute-lock | `tools/swap_daemon.sh`, `sim/patches/04-ap-bringup-l1c2-mutelock.patch` | default; `ODJI_L1C2=read` only checks. Writes only if the five words match stock 01.00.1600 |
| Stall logger | `tools/stall_logger.sh` | logs every stall and restart; restarts on a slow start (bandaid for the slow-lock start) |

Built binaries are not stored here; build them with the scripts. Checked sha256 of the fix32 daemon built from this source:

```
66134007c3b6cdb6b25a3174fe3354dc32d9b940679d0a64a2867944c3904950
```

Going back a step: fix30 (`sim/build30.sh`), fix28 (`sim/build28.sh` with `sim/hook_m7fast/`), fix26 (`notes/standard-fix26.md`).
Built and host-tested but never run on the goggles: fix31 with `sim/hook_m7pick2/`, and patches 01 and 02 in `sim/patches/`.

## Try it yourself

You need DJI Goggles 3 on firmware 01.00.1600, debug (ADB) access, OpenDJI, and an analog 5.8 GHz source
(our ESP32-S3 test transmitter, or a real camera and transmitter).

1. Get ADB access: `notes/root-on-1600.md`.
2. Take the backups and do the full run: `notes/reproduce.md`.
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

1. Find why about 1 bring-up in 5 comes up slow, and confirm the mute-lock and stall fix on other units.
2. Run hours-long soaks to make sure no late stall remains.
3. Try a real analog FPV camera and transmitter and measure sensitivity.
4. Show the picture on the goggles' own screen (OpenDJI's `mod_sdr_view.so`) or stream it to tinkerglass.
5. Clean up the picture: junk rows at the top, the start-up disturbance in each capture window (fix 6 only hides it),
   keeping line lock through receive gaps (`notes/research/gap-tolerant-decode.md`).
6. Find the real cause of the colour moire with audio on.
7. Offer the decoder fixes upstream to OpenDJI.
8. Smaller items: a forced-standard option in the daemon, the "slow state" (about 2 frames/s until restart),
   the OpenDJI build on other toolchains, and the transmitter console hang on a repeated `bars h2`.

## What's in this repository

```
decoder/     patches for OpenDJI's decoder, daemon and radio add-on (colour-fix.patch = fixes 1-14)
sim/         offline simulator, all daemon versions (fix5..fix32), radio add-ons (hook_*),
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
