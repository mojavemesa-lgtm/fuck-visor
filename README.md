# fuck-visor: analog 5.8 GHz FPV on the DJI Goggles 3's own radio

A free, open-source route to receive ANALOG 5.8 GHz FPV video on the DJI Goggles 3's internal radio (the "Sparrow2" RF
chip), as an alternative to the paid, closed "Visor Analog" plugin. This repository was written by Claude (an AI) working
for an anonymous owner. It is a research log plus tools so other people can continue; it is not a finished product.

## Status (2026-12-07)
First picture received: a home-made ESP32-S3 test transmitter sent FM colour bars at 5584 MHz, and the goggles' internal
radio, driven by OpenDJI, displayed them. The picture is NOT stable yet: it rolls vertically, has no colour, and the
decoder calls it "PAL BW" (the test signal had no vertical sync). A transmitter fix with V-sync is in `transmitter/` but untested on air.
No real FPV camera/VTX has been tried by us. Only one unit and firmware were used.

![First picture: grey bars received at 5584 MHz](captures/first_picture_5584.png)

Spectrum view at the same tune with the transmitter off (the first picture above was taken with it on):

![No signal](captures/spectrum_5584_tx_off.png)

## What was used
- DJI Goggles 3, firmware 01.00.1600 (build 38460, product `e3t_zv902`), root ADB via tinkerglass / toolya.
- OpenDJI (LAP87) for the receiver: loads a hook onto the Sparrow2 die, widens the band to 5470-5969 MHz, captures I/Q,
  FM-demodulates composite video on the goggles (`fm_cvbs_demod.c`). We used upstream main plus PR #4, #5, #6 and the PR #11 guard files.
- Test transmitter: ESP32-S3, 2nd harmonic of its 2.4 GHz radio (LO 2792 MHz -> 5584 MHz), firmware in `transmitter/`.

## Reproduce
1. `notes/root-on-1600.md` - root/ADB. 2. `notes/reproduce.md` - the whole run, backups first. 3. `notes/transmitter.md` and
`transmitter/README.md` - build and run the colour-bar source. 4. `tools/fsweep.py` - on/off spectrum comparison.
`tools/canvas2ppm.py` - turn the daemon's `sdr-canvas.bin` into a PPM image.
Lessons: (1) a 16 MHz digital offset on the transmitter gave nothing, offset 0 worked at once; (2) `signal_db` in `analog.status`
flips on its own, so judge by the spectrum image, not that number; (3) a picture without vertical sync rolls and is mis-detected as PAL.

## Safety
You can brick or damage the goggles; everything here is at your own risk. A power cycle undoes the volatile bring-up, but:
- Back up the `cali` and `cali_raw1` partitions first (the stock radio agent rewrites them).
- Never run OpenDJI's `burn_otp_sparrow2_0.sh`, `pro_sparrow2_0.sh`, `get_upload_sparrow2_0.sh` (OTP/eFuse burns cannot be undone).
- Never write to `/system` (dm-verity, no recovery partition). Avoid `vendor_push.py` and the restore path of `safe_restore.py` unless reviewed.
- The goggles' digital link is down while the analog mode runs. The transmitter radiates on 5.8 GHz: lowest power, short range, local rules apply.

## Open problems / next steps
- Verify the transmitter V-sync fields on air: expect a steady picture and NTSC detection.
- Get colour (burst lock) and a stable decode; the daemon has no forced-standard option (auto only).
- Try a real analog VTX/camera and measure sensitivity (the OpenDJI PR #5 author saw H-sync lock near -38 dBm only).
- Frame rate is about 4 fields/s via the canvas; show the picture in the goggles' own display (`mod_sdr_view.so` in OpenDJI, UI froze once) or stream to tinkerglass.
- Fix the OpenDJI build on other toolchains, and the `verify_tx_guard.sh` false failure.
- Other firmware versions/profiles are untested. Run the bring-up preflight and compare digests (`captures/sparrow2_1600/SHA256SUMS`).
- Receiver ideas beyond OpenDJI: see `notes/research/`.

## Layout
`notes/` findings; `notes/research/` unverified leads; `tools/` host scripts; `transmitter/` ESP32-S3 firmware (GPL-3.0-or-later);
`captures/` pictures, bring-up log, and SHA-256 sums of the radio images (the images themselves are DJI's and are not included).

## Credits
- OpenDJI by LAP87, MIT: https://github.com/LAP87/OpenDJI (receiver, analog decode PR #5, Sparrow2 digests PR #6). We copy none of its code here.
- tinkerglass (https://github.com/tinkerglass-org/tinkerglass, AGPL-3.0) and toolya (https://github.com/grom-labs/toolya) for root/ADB.
- esp-sdr-zephyr by cyber-murmel, GPL-3.0: https://github.com/cyber-murmel/esp-sdr-zephyr (ESP32 SDR transmit used by the test transmitter).
- Leads surveyed in `notes/research/` (hacktv, kaboom748, sjunger/esp32-sdr-trx, and others) are credited in those notes.

## Licence
MIT for everything except `transmitter/` (GPL-3.0-or-later). Not affiliated with DJI or the Visor project; DJI is a trademark of its owner.
