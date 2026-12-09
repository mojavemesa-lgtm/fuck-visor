# What this project is (read first)

## The hardware
- **The goggles:** one pair of DJI Goggles 3 that the owner bought and owns. They are a head-mounted video display
  (a screen you wear), not an aircraft and not a flight controller. Firmware 01.00.1600.
- **The test transmitter:** a separate ESP32-S3 board on the owner's bench (`transmitter/`). It sends a colour-bar test
  picture, like a TV test card, so there is a known signal to receive. It stands in for an ordinary analog FPV camera
  transmitter, at the lowest power and short range. It is a separate device and is not connected to the goggles.

## The goal
Show ordinary analog 5.8 GHz FPV video (the open, unencrypted NTSC/PAL kind that hobby FPV cameras broadcast) on the
goggles' screen, using the radio chip already inside the goggles. GPL-3.0-or-later licence; builds on the open-source OpenDJI
project.

## What the goggles code does and does not do
- **Receive only.** The goggles code only listens. The radio's transmit registers are blocked in code
  (`s2_is_write_forbidden()` in `sim/hook_m7pick2/s2_addr_guard.h`, also in the daemon), so the goggles cannot transmit
  while our code runs. Their own digital link is down while the analog mode runs.
- **Temporary.** The radio add-on runs only in the radio chip's working memory, and the receiver program runs from
  `/data/local/tmp`. A power cycle puts the goggles back to stock. We never write to `/system`.
- **No secrets.** No encryption keys and no DJI firmware files are stored here (only checksums of the owner's own
  backup). We do not decrypt or remove any copy protection.
- **Our own device only.** Access is through the goggles' own ADB debug connection on the owner's goggles. Nothing here
  touches anyone else's device or network.

## The main work
Signal processing and video: FM demodulation, sync, colour decoding, antenna choice, frame rate, and drawing the
picture on the goggles' screen. Most of the code is ordinary DSP and Linux display code.

## Words we use
Describe the work in plain engineering words: "load a test program into the radio chip's RAM", "read the firmware
header", "tune the receiver", "display plugin". Put a short comment next to every raw memory address saying what it is.
