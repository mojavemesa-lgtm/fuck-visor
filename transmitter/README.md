# fpv-bars-tx: FM analog colour bars from an ESP32-S3 (bench test transmitter)

Sends analog FM video (NTSC colour bars) from an ESP32-S3 using esp-sdr-zephyr "loop transmit". At the default setting the
radio's local oscillator is at 2792 MHz and its 2nd harmonic is the 5584 MHz signal. Bench use only: tiny power, receiver a few
inches away. Gain starts at the lowest step and nothing transmits at boot. Licence: GPL-3.0-or-later (see `LICENSE`; the
code uses the GPL-3.0 esp-sdr-zephyr API and follows its `samples/tx_tone` radio calls).

Tested boards: ESP32-S3 N16R8 dev board (`esp32s3_devkitc/esp32s3/procpu`) and a WeAct S3 Mini variant
(overlay/conf in `app/boards-extra/`, 2 MB quad PSRAM, console on the native USB port).
The weact files were committed but the exact build flags used for them are not recorded; try
`-DEXTRA_CONF_FILE=...weact-s3-mini.conf -DEXTRA_DTC_OVERLAY_FILE=...weact-s3-mini.overlay` (unverified).

## Build (Zephyr workspace from esp-sdr-zephyr)
Follow https://github.com/cyber-murmel/esp-sdr-zephyr (we used commit `268a2e7`) to set up its west workspace, Zephyr SDK and
Python venv, then from the workspace:
```
west build -p always -b esp32s3_devkitc/esp32s3/procpu -d build-bars /path/to/this/repo/transmitter/app
west flash -d build-bars --esp-device /dev/ttyUSB0
```
Board in download mode (hold BOOT, tap RESET) if auto-reset fails. Check the port first; never flash the goggles.
Without west: `python3 -m esptool --chip esp32s3 -p /dev/ttyUSB0 write_flash 0x0 build-bars/zephyr/zephyr.bin`.

## Use
Shell on the board's serial port, 115200 8N1, prompt `uart:~$` (`tools/barsctl "cmd"` sends commands from a PC; needs pyserial).
```
bars gain 17        # power step, 0 = weakest
bars start          # colour bars on air;  bars stop
bars carrier        # plain carrier (for finding the signal in the spectrum image)
bars h2 [MHz]       # 2nd harmonic target, default 5584;  bars h3 [MHz] (5800);  bars h1 [MHz] (2440, 2400..2483)
bars target|harmonic|dev|gain|polarity|offset|amp
bars set <knob> <value>   # NTSC timing/levels; changing settings while on air restarts the loop
```
Keep `bars offset 0`: a 16 MHz digital offset gave nothing on the goggles, offset 0 gave a strong signal at once.

Field structure (`bars fields 1`, default): bank 0 = 2 lines of bars, bank 1 = [equalising-pulse line (2.3 us pulses per
half line), broad-pulse line (27.1 us)]. The sender plays 128 bars loops, then bank 1 three times = 262 lines per field
(progressive, not interlaced 262.5). Defaults: colour burst 40 IRE p-p (standard), deviation 6 MHz p-p.
Verified on air 2026-12-07: clean, stable NTSC picture; full colour once the receiver runs the decoder fix in `decoder/`.
`bars fields 0` = old 2-line loop (rolls), `bars fields 2` = vertical-interval bank only. Design notes: `vsync-design.md`.

## Host check, no hardware
`python3 -I host/bars_check.py out.png [-- harm target dev offset amp mode]` (needs gcc, numpy): builds the same sample buffer,
FM-demodulates it, checks the loop seam, levels and sync, writes a PNG.
