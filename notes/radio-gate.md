# The radio's on/off listen cycle ("gate"): findings and plan (2026-12-08)

Status of this note: measurements are from one Goggles 3 (firmware 01.00.1600, standard daemon, 5584 MHz, ESP32 test
transmitter). Everything marked "measured" was run live on the goggles; "argued" was worked out from existing logs only.

## Measured: the receiver listens in a 507 ms cycle (fix 13 `gate-scan`)
- `gate-scan N` sends back-to-back 1 ms probe captures (the same call the stock firmware uses for its own gate probe) and
  logs the signal level of each. Data: `gatecycle_bars_on.txt`, `gatecycle_bars_off.txt`, `gatecycle_live1.txt`.
- Cycle period 507 ms, very steady (506.9 ms, min/max within 503-511 ms). Per cycle three equal parts of about 169 ms:
  dead (level near the noise floor), weak, strong. The receiver is "listening well" for about one third of the time only,
  and the weak third still carries some signal, so useful video is available for roughly 338 ms of each 507 ms.
- The older "about 51 ms on / 60 ms off" figure in `research/radio-rx-gating.md` (taken from another firmware) does NOT
  fit this unit.
- The decoder already takes everything the radio hands over; the snow shown on a miss is a fake overlay
  (`apply_holdover_snow` in the daemon), not part of the signal.
- Why it matters: the radio delivers one 16 ms window per request and the request-to-header gap (about 40 ms) is the radio
  front end's own schedule. With `set-gate 0` (fix 12) the radio returns partial windows instead of waiting for the
  receiver to become active: more refreshes per second, but less video per second and worse lock (notes/fix12.md). So host
  tricks cannot beat this; the next lever is on the radio side, keeping the receiver active continuously.

## Measured: "the thirds are not the two antennas taking turns"
`SCAN_CH` probes read both antennas in the same 1 ms window. In every third both antennas move together (dead third:
both at the floor; weak third: antenna 2 about 17.6 dB below the strong third and antenna 3 at the floor). So the thirds are
not antenna switching.

## Argued, not yet measured: the thirds are receiver gain states
Earlier work with the goggles as a signal analyser (`goggles-as-analyser.md`) found three receiver gain states for one and
the same input, at about 6 / 230 / 1800 counts rms. The gate-scan thirds, converted to the same unit, are 6.9 / 253 / 1924
counts: the same three levels. So the "dead third" may just be the lowest gain step and not "radio off". Next safe test:
capture raw I/Q during a dead third and look for the carrier at a low level (gain) versus pure noise (radio elsewhere).

## Public lead (credit): Cloud-121/DJI-Googles-3-RE-ANALOG
https://github.com/Cloud-121/DJI-Googles-3-RE-ANALOG (no licence file; same firmware 01.00.1600). It reports stopping the
firmware's idle-search gate with a small code patch plus a runtime flag, giving continuous frames, and its reported gate
(about 525 ms off) is close to our 507 ms cycle, so the lead fits our unit. We use it as an idea only: nothing is copied
here, and its patch words are not reproduced in this repo. If you want to try it, read the original and ask its author.
Our own checks of it:
- Applying a one-call patch at start-up (a no-op over the retune call inside the idle-search function) was verified by
  read-back, and the radio booted and ran normally, but the gate-scan cycle stayed the same: 506.9 ms / off 169.9 ms
  patched against 507.1 / 169.7 and 507.5 / 168.2 on the same boots unpatched. So that one call alone does not remove our
  gate (measured).
- Returning at the entry of the idle-search function makes the radio die (the hooked AP enumerates, then the radio's USB
  device disappears after the stock agent starts). Normal bring-up restores it without a power cycle. So the function is
  live and needed (measured).
- A runtime flip of the scan-slot flag words with fix 14 `w32` (flag cleared, read-back verified) changed nothing visible:
  baseline 21.85 seq/s / 9.32 locked per s, flag cleared 22.39 / 10.01, restored 21.93 / 9.55 (noise level;
  `peek_slot_live1.txt`).
- The lead's own notes show no dead window for either of its test cases, so its test may not show that the patch removed
  a gate; and one of its flag bytes needs a write that a plain 32-bit write of 1 would miss. Treat it as unproven.
The scripts for the two start-up patch tests are not published here (they change firmware code in RAM at bring-up and one
of them kills the radio until the next normal bring-up).

## Plan, safest first
1. Runtime changes of scan-slot words through the hook (fix 14 `r32`/`w32`, data memory only). Done once: no effect.
2. Dump the plaintext radio firmware code from the goggles you own and read the gate logic (not published: it is DJI
   code). The write-up of what it turns out to do belongs here.
3. If a patch is found that keeps the receiver active, apply it at bring-up and re-run `gate-scan 4000`; the cycle should
   disappear from the log (compare with 507 / 169 ms).
4. Try the raw I/Q test for the dead third (gain-state hypothesis above).

## Ruled out
- The upstream OpenDJI raw I/Q stream is not gapless (the radio ring fills at 122.88 MB/s while USB moves about 25.5 MB/s,
  so it skips silently) and does not touch the gate (`research/upstream-raw-stream.md`).
- A second shared-RAM buffer for double buffering: no free space was found (`research/radio-side-speed.md`).
