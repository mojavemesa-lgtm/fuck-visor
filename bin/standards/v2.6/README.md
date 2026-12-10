# v2.6 (2026-12-10) - AnalG3N whole stack + our colour / saturation / field-flywheel fixes

PUBLIC COPY NOTE: this folder holds only text here: this README, MD5SUMS (hashes of the files on our goggles, for checking your own build), stream.src, and src/ (analg3n-full.patch, mk.sh, the two AnalG3N licence texts). The binaries listed below (daemon, hook, receiver switch, USB3 tool, sender) are NOT stored in this repository, and the private-only files `analog.cmd` and the full source copies are left out. To rebuild the daemon: check out AnalG3N commit 2365b05, `cd sdr`, `patch -p1 < <this repo>/bin/standards/v2.6/src/analg3n-full.patch` (patches `s2_sdr_daemon.c` and `fm_cvbs_demod.c`), then `sh mk.sh out` with clang + ld.lld; the output md5 was 8f096db1b76d67120e8723220188a621 on our build. The step patches are in `tools/analg3n_bridge/` (tmp-path, colourfix, satfix, flywheel). `tools/restore_v26.sh` expects the pinned binaries in this folder, so it works only for someone who has built them.

Plain words: the goggles decode the analog picture with the AnalG3N decoder (their daemon, hook, receiver switch, USB3 tool; project rule: their decoder stays), patched by us in three places, and the picture goes straight from their shared memory to the PC through our always-on stream (odji_canvas_tx -s, marker stream.src). Receive only; all goggles state is RAM and goes away on a power cycle.
Measured (research/analg3n-whole-live-1210.md, ninth helper): bar end stable 99.9 % of commits (was 57-59 %), 58.1 pictures/s (field rate 59.94), daemon CPU 1.20 cores (1.196, -17 %), colour on (NTSC burst reference + V sign fix, saturation 0.57 of nominal).
Restore in one command (from ~/free-visor, on the PC, goggles connected by adb): `tools/restore_v26.sh`   (preview with `DRYRUN=1 tools/restore_v26.sh`: checks MD5SUMS, prints each step, changes nothing.)
It checks every file here against MD5SUMS, copies pinned files back to tools/ if they differ, pushes the sender if the goggles copy differs, then runs tools/start_analg3n.sh and restarts the goggles-stream service. Then check ~58 pictures/s and `tools/goggles_snap`.
Back to ours: see the private command notes (not published) "AnalG3N UNDO back to ours" then `tools/swap_daemon.sh v2.4`. Note: swap_daemon.sh with no argument now means "newest of OUR versions" (v2.4); `swap_daemon.sh v2.6` prints a pointer to restore_v26.sh. `swap_daemon.sh status` does not know v2.6 (start_analg3n.sh writes no marker file; not changed).

## Files (all md5 in MD5SUMS; each one was md5-compared with the live copy on 2026-12-10)
Goggles side, live path -> file here:
- /data/local/tmp/s2_sdr_daemon -> s2_sdr_daemon  8f096db1b76d67120e8723220188a621 (their daemon + tmp-path + colourfix + satfix + flywheel; tool commit 2b45544)
- /data/local/tmp/s2_usb3_ctl -> s2_usb3_ctl  a193cc35c90e8b8bd912118a6c15da0f (their, unmodified)
- /data/local/tmp/die_probe -> die_probe  aeb183415ba6eb61883875241acb0c44 (their)
- /data/local/tmp/shm2canvas -> shm2canvas  bd647b4bb1de245796ab4520e1bb0a6f (ours; bridge fallback only, not running)
- /data/local/tmp/odji/s2_ap_hook_g3.bin -> s2_ap_hook_g3.bin  617c6271908788483147f63a320475d6 (their receiver hook)
- /data/local/tmp/odji/s2_rf_switch.sh -> s2_rf_switch.sh  6dff969065bec4446086c8643b370e4b (their; path edit)
- /data/local/tmp/odji/analog.cmd -> analog.cmd  (record only: live command file, snapshot of the 721-byte content at freeze time; it is appended by the daemon start and start_analg3n.sh and is NOT restored)
- /data/local/tmp/odji/stream.src -> stream.src  (marker: sender reads the picture from /data/local/tmp/odji/tmp-sdr-shm.bin; start_analg3n.sh writes it)
- /data/local/tmp/odji_canvas_tx -> odji_canvas_tx  73a90bb04edbb6d638ce70d654563d98 (our sender, run with `-p 250 -q 90 -s <shm path>`), source odji_canvas_tx.c (68b84fc8...; differs from the v2.5 sender: `-s` shm direct read)
PC side (running copies in tools/): goggles_stream.py, goggles_snap, live_view.py, goggles-stream.service (same md5 as ~/.config/systemd/user/goggles-stream.service), start_analg3n.sh (the script that starts this state).
Source to rebuild the daemon: upstream AnalG3N 2365b05 sdr/*.c,*.h + src/analg3n-full.patch (both patched files), mk.sh (clang build line); step patches (tmp-path, colourfix, satfix, flywheel) with colourfix.py, flywheel_apply.py are in tools/analg3n_bridge/. Rebuild proven 2026-12-10: upstream + analg3n-full.patch + `sh mk.sh out` gives md5 8f096db1b76d67120e8723220188a621. Tools: clang + ld.lld.
Not in git before this freeze: only analog.cmd and stream.src (both stored here now). The goggles also hold our v2.4 backups in /data/local/tmp/ours-bak-1210 (die_probe, s2_usb3_ctl, s2_sdr_daemon, s2_ap_hook.bin; those equal bin/standards/v2.4 pieces, needed by start_analg3n.sh as its abort check).

## Licence
AnalG3N parts come from LAP87/AnalG3N (commit 2365b05, v9.1; https://codeberg.org/yi5/AnalG3N). Its tree has LICENSE = GNU GPL v3 (HEAD commit "relicense AnalG3N to GPL-3.0-or-later") and LICENSE.MIT (MIT, Copyright (c) 2026 LAP87, kept for the earlier MIT-licensed releases). Copies: src/AnalG3N-LICENSE-GPL-3.0, src/AnalG3N-LICENSE.MIT. Our patched sources and the stored binaries of their code therefore fall under GPL-3.0-or-later; keep the credit and licence lines. This repository is published under GPL-3.0-or-later (see CREDITS.md).
