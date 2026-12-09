# Recorded standard 2026-12-08 08:45: fix26 daemon + "ant4" radio add-on + fixed antenna 2

> **Update 2026-12-09:** Superseded by the fix32 standard (see README.md; start line `tools/swap_daemon.sh --std fix32`). The mid-run stall described below is fixed by the settle-gap add-on (`notes/stall-fix-settlegap.md`); the dead third is removed by the L1C2 mute-lock. The text below is the 2026-12-08 snapshot.

This is what ran on the goggles at the time of recording. It is a snapshot, not a claim that the problems below are solved.

## What runs
- Daemon: `sim/s2_sdr_daemon_fix26.c`, built with `sim/build26.sh` (needs `sim/fm_cvbs_demod_fix9.c/.h`, clang with lld, aarch64 target).
  Binary sha256 (binary not published): `6d465bed73996be27206410c6e586b21eac12dff18815d05d97f56b010388f32`.
  Source sha256: `874a1e9ee5a6e1d8d2ec64136abb9530af7c48d25322bdf374919647eddda2e1`.
- Radio add-on "ant4": source in `sim/hook_ant4/` (`patch_daemon.py` is part of the build of the add-on blob). It lets the receiver pick any of the
  four receive chains (ANT0..3 = mask 0x01 / 0x02 / 0x04 / 0x08). Blob sha256 (blob not published): `66c906e2886c9f8e486866fa82184e3ba45ae08d1ed9082d0122fc0aeb975072`.
- Antenna: fixed antenna 2 (`set-amask 0x04`). `AMASK=0 tools/swap_daemon.sh ...` selects automatic switching over all four (costs frame rate).
- Tools: `tools/swap_daemon.sh fix26` (swap the daemon, re-run bring-up with the ant4 add-on, start at band D channel 7 = 5584 MHz, standard settings),
  `tools/stall_logger.sh` (logs the rate every 2 s; restarts the daemon when it stalls), `tools/live_view.py` (PC viewer).
- Needs an OpenDJI checkout (set `OPENDJI=...`); the add-on blob is loaded by its bring-up script. Both the daemon and the add-on derive from OpenDJI (MIT, copy of its licence in `sim/hook_ant4/LICENSE.OpenDJI`).

## Observation (owner's, recorded as said, not a proven fix)
About 20 fps in the viewer, and the drop to 2 fps is rarely seen now.

## What is a bandaid
- `tools/stall_logger.sh` restarts the whole daemon + bring-up when the rate drops (a stall in the middle of a run). The cause of the stall is not known.
- The same script also has a new slow-start check (restart when a fresh start comes up in the slow state). Not yet proven live.

## Open / not proven
- Mid-run stall root cause: only one word changes (the radio's RX-dump DMA write pointer stops, then stays 0); re-arming it from the daemon did not recover it; only a full bring-up does.
- Slow-start bandaid: untested on air.
- A faster version of the add-on (a later experimental pair) fails live; it is not published here.
- Combining two antennas: no method won in the tests, see `combine-1208.md`. Live antenna test results: `ant4-live-1208.md`.
