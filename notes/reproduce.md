# Step-by-step: receive analog 5.8 GHz on the Goggles 3 internal radio

Written by Claude (an AI) from a real run on one unit, firmware 01.00.1600 (build 38460, product `e3t_zv902`,
profile `za530_pro`). The receiver is OpenDJI (https://github.com/LAP87/OpenDJI), not our code. "V" = volatile
(undone by a goggles power cycle), "P" = persistent file/partition change.

Citations like `s2_ap_bringup.py:594` point into OpenDJI as of the tree we used (main `c140dbf` plus PR #4, #5, #6 and
the address-guard files of PR #11). Re-check which of those PRs are merged upstream before you start. We built
the daemon on a PC with an aarch64 clang; two small local edits were needed (`-fuse-ld=lld`, and `/tmp/` -> `./` in
`build.sh`). `verify_tx_guard.sh` false-failed on one ELF with gcc 13.2.1 (the guard call is in the source) and
`odji_analog_start.sh` aborts because of it, so use the manual sequence below instead of that script.

## 0. Things we did not run, and why (none of them was tried; the reasons are from reading the scripts)
- `burn_otp_sparrow2_0.sh`, `pro_sparrow2_0.sh`, `get_upload_sparrow2_0.sh` (OpenDJI): OTP/eFuse programming. One-time burns
  cannot be undone, and nothing in this work needs them.
- Writing `/system`: dm-verity is on and the goggles have no recovery partition, so a bad write can brick the unit.
- OpenDJI `mods/vendor_push.py` (remounts `/vendor`) and the RESTORE path of `safe_restore.py` (an unpatched `dd` write):
  persistent writes to partitions; read them line by line before use.

## 1. Root + ADB (once per boot)
ADB access comes from the public tools tinkerglass (https://github.com/tinkerglass-org/tinkerglass) / toolya
(https://github.com/grom-labs/toolya); follow their READMEs. `adb shell id` must say uid=0.

## 2. Back up calibration (read-only, strongly advised)
The stock radio agent restart in step 4 re-flushes `cali` / `cali_raw1` (OpenDJI PR #5 measured drift). Copy them first:
`python3 tools/safe-restore/safe_restore.py backup --partitions cali cali_raw1` (OpenDJI; backup path only uses `dd if=`).
Keep the backup off the goggles.

## 3. Pre-flight (no GPIO touched)
```
adb push sdr/die-usb/die_probe /data/local/tmp/die_probe && adb shell chmod 755 /data/local/tmp/die_probe
python3 sdr/s2_ap_bringup.py --selftest
python3 sdr/s2_ap_bringup.py --preflight-only
```
Expect product `e3t_zv902`, build 38460, profile `za530_pro`, ap/l1c digests known (ours: `captures/sparrow2_1600/SHA256SUMS`).
Stop if the profile is not `za530_pro` or digests are not recognised (another profile would stage different images).
Push `die_probe` BEFORE the real bring-up, otherwise the die is left in BootROM until the agent is restarted.

## 4. Bring-up (about 30-60 s; the goggles' digital link is DOWN from here until you restore)
`python3 sdr/s2_ap_bringup.py`. What it does (all RAM/USB, nothing flashed): stops `dji.sdrs_agent_service`, pulses gpio0
to bring the Sparrow2 die up through OpenDJI's documented sequence (details in the OpenDJI README), loads OpenDJI's ITCM hook at 0x51000, widens the allowed window to 5470.5-5969.5 MHz ("Band 4"), boots the AP, waits for USB3 2ca3:1020, restarts the stock agent.
Good log: `captures/bringup.log` (ends with hooked AP enumerated at 5000 Mbps and a PONG). The script labels the target
"fw 01.00.1400" - cosmetic. If it fails mid-way, power-cycle the goggles (V state is gone) and retry at most once.
The LK byte patch at 0x6110bcc9 is written blind; it worked on 1600 on our unit.

## 5. Start the daemon and tune
```
adb push sdr/s2_sdr_daemon /data/local/tmp/ ; adb shell 'chmod 755 /data/local/tmp/s2_sdr_daemon; mkdir -p /data/local/tmp/odji'
adb shell /data/local/tmp/s2_usb3_ctl ping            # expect PONG
adb shell 'nohup /data/local/tmp/s2_sdr_daemon --daemon >/data/local/tmp/odji/sdr-daemon.log 2>&1 </dev/null &'
adb shell 'echo "set-mode analog band D ch 7 freq 5584" >> /data/local/tmp/odji/analog.cmd'
```
**Current standard (2026-12-09): fix32.** Build the daemon from `sim/s2_sdr_daemon_fix32.c` (with `sim/fm_cvbs_demod_fix32.*`), push it as `/data/local/tmp/s2_sdr_daemon.fix32`, then run `OPENDJI=/path/to/OpenDJI tools/swap_daemon.sh --std fix32`. That swaps the daemon, runs the bring-up with the on-radio hook (settle-gap variant), applies the L1C2 mute-lock writes (default; opt out with `ODJI_L1C2=read|off`), uses antenna mask 0x04, tunes D7 5584 and sets the demod options. Result: about 17.8 locked windows/s, no empty windows, no capture stall in a 40 min run (longest clean run 47 min).

**Older option (fix14, 2026-12-08):** apply `decoder/colour-fix.patch` AND `decoder/onradio-hook.patch` to OpenDJI, build as in `decoder/README.md`, push the daemon as `/data/local/tmp/s2_sdr_daemon.fix14`, then run `OPENDJI=/path/to/OpenDJI tools/swap_daemon.sh` with no arguments (no arguments = fix14). That swaps the daemon, runs the bring-up with the on-radio hook (`--onradio`), tunes D7 5584 and sends `set-demod radio`, `set-presend 1`, `set-sleep 0`, `set-window 30`, `set-workers 2`, `set-gate 0`, then `set-antenna N` with N = the antenna diversity picked.
With fix14 expect about 20 canvas updates/s with colour bars on air (measured once; about half of them locked in the later tests, `analog.status` `demod_radio_locked/demod_radio_frames`). If it drops to about 2/s, run the script again (the capture stall, since fixed by the settle-gap add-on, see below).
With the earlier fix 11 settings it was about 9.7-12/s with 87-89 % of radio frames locked;
the daemon falls back to raw I/Q by itself (`demod=raw-FALLBACK`). The hook lives in RAM only: a power cycle undoes it. After every
`pkill s2_sdr_daemon` the bring-up must run again. Optional: `gate-scan 4000` (experimental patch) writes the receiver's listen
cycle to `/data/local/tmp/odji/gatecycle.txt` (measured 507 ms here, `notes/radio-gate.md`).

Tuning by raw MHz works whatever the band letter (the `freq` field sets the frequency). Tunable: 5130-5249 and
5470-5969 MHz only (NF = 2284 + (MHz-5470)); 5584 MHz is inside. Optional scan: `echo "search common" >> analog.cmd`.

## 6. Look at the picture
Frame file `/data/local/tmp/odji/sdr-canvas.bin`: 64-byte header + 640x360 u32 pixels (0xAARRGGBB).
```
adb exec-out cat /data/local/tmp/odji/sdr-canvas.bin > c.bin && python3 -I tools/canvas2ppm.py c.bin c.ppm
```
The canvas shows either the decoded picture or an RF spectrum + waterfall fallback. The header line printed by
`canvas2ppm.py` gives mode (1 analog), frequency, signal dB and hsync score. About 4 fields/s.

## 7. Transmit something to receive
See `notes/transmitter.md` and `transmitter/`. Compare the spectrum image with the transmitter off and on
(`tools/fsweep.py`). Do not trust `signal_db` in `analog.status`: it flipped between -64 and -97 on its own with
no signal at all.

## 8. Restore stock
```
adb shell pkill -x s2_sdr_daemon ; adb shell setprop dji.sdrs_agent_service 1
```
then power-cycle the goggles (the hooked AP stays hooked until reset). Remove pushed files from `/data/local/tmp` if wanted.

## Risks noted (OpenDJI side)
- Blind `mb` writes into LK RAM - worst case the die hangs until a power cycle.
- The stock `dji.sdrs_agent` is DJI code and owns the radio; we do not control what it does. It re-flushes calibration.
- No flash/partition/OTP write was found in the run path by static reading (`s2_ap_bringup.py`, `sparrow2_lk_dump.py`,
  `s2_sdr_daemon.c`, hook). TX is guarded by `s2_addr_guard.h` (TXDFE 0x52080000-0x520a0000 and CP/TX 0x50013150-60
  are write-forbidden). Avoid `s2_usb3_ctl w32`.
- The PR #5 claim "real VTX decoded" is text only. Our own first picture (README) is the only capture we know of.

## What happened on the live run (fw 1600, 2026-12-07)
1. Bring-up OK, scan found nothing useful (noise -90 dBm at 5584).
2. Test transmitter with a 16 MHz digital offset: nothing seen anywhere in 5520-5616 MHz. Plain carrier at gain 0-17: nothing.
3. Offset 0 (ESP32-S3 LO at 2792 MHz, 2nd harmonic 5584.000): strong carrier spike at once (-38 to -55 dBm), then colour bars
   gave a picture: 7 grey bars, decoder says "PAL BW, H450 V2", -40 dBm, rolling vertically, no colour.
   Cause: the transmitted loop was only 2 lines with no vertical sync, and OpenDJI's `fm_cvbs_demod.c` chooses NTSC/PAL from
   vsync spacing. The transmitter source now has V-sync fields (bank switching), not yet verified on air.

## Known limits found 2026-12-08
- Since 2026-12-09 the L1C2 mute-lock (default in `tools/swap_daemon.sh`) removes this. Without it, expect about a third of every 507 ms radio cycle to be empty on antennas 2 and 3 (the "dead third"; 0 and 1 untested); use ANT2 (set-antenna 1), the best single chain.
- Expect the capture to freeze after a few minutes (RX DMA write pointer 0x5002005c goes to 0). Redo the bring-up (step 4) and restart the daemon. **Update 2026-12-09:** with the settle-gap add-on (`notes/stall-fix-settlegap.md`, default in `tools/swap_daemon.sh`) the freeze did not recur in 40 and 47 min runs; redo the bring-up only if it still happens.
- Details, what was tried and what is still untested: the "Findings 2026-12-08" section of the README.
