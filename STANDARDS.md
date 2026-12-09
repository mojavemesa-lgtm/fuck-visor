# Goggles standards (newest first)

Say "go back to v1" or "what is on the goggles?". Table for the scripts: `tools/standards.tsv` (newest = last line).

Rule: a new number is given ONLY when a setup becomes the default after passing a soak. Test builds get no number.

Check what is running: `tools/swap_daemon.sh status` (reads the marker file `/data/local/tmp/analog_version` on the goggles and checks the running daemon md5 against the table; prints `unknown/test build` if they do not match).
Add a version: copy its hook to `bin/standards/vN/`, add one line to `tools/standards.tsv`, update this file.


## Public copy: how to get the files the loader checks
Our own add-on and daemon binaries are NOT stored in this repository (build output, git-ignored). Build them, then pin them where `swap_daemon.sh` looks (md5 values below were checked: our builds from these sources give the same md5):
```
sim/build_hooks.sh cs ov                      # -> bin/s2_ap_hook_g3.m7pick-cs.bin, -ov.bin
sim/build35.sh; sim/build33b.sh               # -> bin/s2_sdr_daemon.fix35, .fix33b
mkdir -p bin/standards/v2 bin/standards/v2.1 bin/standards/v1
cp bin/s2_ap_hook_g3.m7pick-cs.bin bin/standards/v2/; cp bin/s2_ap_hook_g3.m7pick-cs.bin bin/standards/v2.1/
cp bin/s2_ap_hook_g3.m7pick-ov.bin bin/standards/v1/
```
Needs clang + lld, arm-none-eabi-gcc, and `ODJI` pointing to your OpenDJI checkout. The "Commit:" ids in this file are from our private working history and do not exist here; the sources are under `sim/`.

## v2.1 - current standard (default from 2026-12-09, set in the v2.1 commit)
- Plain words: exactly v2 (same fix35 daemon, same "cs" hook, antenna 2 fixed) plus the slow-start guard with temperature logging (BANDAID, notes/BANDAID-slowstart.md). The goggles side is unchanged; the guard runs on the PC inside `tools/swap_daemon.sh`.
- Daemon: `bin/s2_sdr_daemon.fix35` md5 a0081f31d13dfa77de2f73efa5a771c2 (same as v2)
- Hook: `bin/standards/v2.1/s2_ap_hook_g3.m7pick-cs.bin` md5 d102a89840536cebcaad0af255c4b418 (same file as v2)
- Guard (pinned, copies in `bin/standards/v2.1/`): `tools/slowstart_guard.sh` md5 f72e7f35568ee959ce4936eada8dfbe8, `tools/slowstart.conf` md5 9afbbe4daafe0c09528b92eedce3f0a1 (MODE=redo). Check: `md5sum tools/slowstart_guard.sh tools/slowstart.conf`. Not enforced by the loader (record only).
- Log lines carry `soc_t0_c` and `soc_t4_c` (SoC on-chip monitor points, degrees C); `tools/slowstart_pull.sh --temp` shows slow rate per temperature bin.
- Marker: a start-up through v2.1 writes `v2.1`; the goggles that were started before this (marker `v2`) keep reporting `v2` until the next start-up. `status` accepts both because the daemon md5 is shared.
- Load: `tools/swap_daemon.sh v2.1` (or no argument). v2 stays loadable: `tools/swap_daemon.sh v2`. Note: `v2` loaded by name also goes through the guard (it is a PC-side wrapper); `SLOWSTART=off` for a guard-free v2.

## v2 - old standard (default 2026-12-09 07:56 to v2.1)
- Plain words: the continuous-ring capture ("cs" hook) with the fix35 daemon, antenna 2 fixed. About 34.6 fields/s (15-min soak clean, avg 34.2).
- Daemon: `bin/s2_sdr_daemon.fix35` md5 a0081f31d13dfa77de2f73efa5a771c2
- Hook: `bin/standards/v2/s2_ap_hook_g3.m7pick-cs.bin` md5 d102a89840536cebcaad0af255c4b418 (cs build from commit c4b8bd0)
- Antenna mask AMASK 0x04
- Commit: c4b8bd0 (hook); default set in b548986
- Load: `tools/swap_daemon.sh v2`

## v1 - old standard (live 2026-12-09 05:16 to 07:56; after the 12-08 stall fix)
- Plain words: the overlap ("ov") hook with the fix33b daemon, antenna 2 fixed. About 25 fields/s.
- Daemon: `bin/s2_sdr_daemon.fix33b` md5 1abbc94f3f97672e8b3ccfcc93e6a165
- Hook: `bin/standards/v1/s2_ap_hook_g3.m7pick-ov.bin` md5 b678df6dc4e50d68f6313112e54eef44 (m7pick-ov, commit 00e2025 and later fixes; daemon eb6a475)
- Antenna mask AMASK 0x04
- Commit: e8aaba5 (made the default)
- Load: `tools/swap_daemon.sh v1` (alias `--old`)

Each swap checks both md5s before loading, and uses the pinned hook copy in `bin/standards/vN/`, so rebuilding a hook in `bin/` cannot change what a version means.
