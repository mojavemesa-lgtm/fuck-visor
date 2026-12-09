# Credits

This project builds on other people's open-source work. Licences below were read from each project's own LICENSE file (triversity, AnalogAscention and esp-sdr-zephyr re-checked on their GitHub pages on 2026-12-09).

| Project | Author as published | Licence | URL | What we used, where |
|---|---|---|---|---|
| OpenDJI | LAP87 ("Copyright (c) 2026 LAP87") | MIT | https://github.com/LAP87/OpenDJI | Base of our decoder: their files `sdr/fm_cvbs_demod.[ch]`, `sdr/s2_sdr_daemon.c`, `sdr/s2_ap_hook.c`, `s2_addr_guard.h`, `s2_ap_hook.ld`, `s2_ap_bringup.py` (paths in the OpenDJI repo, not in this one). Our variants: `sim/fm_cvbs_demod*`, `sim/s2_sdr_daemon_fix*.c`, `sim/hook_*/`, patches in `decoder/` and `sim/patches/`. The OpenDJI tree on the goggles side is theirs plus our patches. |
| SlayMedia fork of OpenDJI (branch feat/sdr-safety-guards) | SlayMedia | MIT (fork of OpenDJI; upstream PR #11) | https://github.com/SlayMedia/OpenDJI | Idea and command numbers (CMD_FM_DEMOD) for the integer FM discriminator (`sim/hook_*/s2_fm_disc*.h`, rewritten by us); AGC gain commit b85cd33 referenced in `tools/live_gain_probe.py`. |
| AnalG3N | yi5 on Codeberg; files carry "Copyright (c) 2026 LAP87" | MIT | https://codeberg.org/yi5/AnalG3N | Click despiker (`sim/fm_cvbs_demod_fix32.c`, from `sdr/fm_cvbs_demod.c` d624f1d); post-filter copy `sim/branch_analg3n/analg3n_pp.c`; line-period fit + pause line math copy `sim/branch_tbc/tbc_fit.h` (private, not in this repository); L1C2 mute-lock register words from AnalG3N's `sdr/s2_rf_switch.sh:380-391`, used in our patch to OpenDJI's `s2_ap_bringup.py` (`sim/patches/04-ap-bringup-l1c2-mutelock.patch`, `tools/swap_daemon.sh`). |
| triversity (C5VRX) | Twotoz | GPL-3.0-only (LICENSE file and README of the repo) | https://github.com/Twotoz/triversity | MRC envelope-moment weights and phase tracker used in our private two-antenna combiner experiments. Derived files, published here under GPL-3.0-only (their own SPDX line says so): `sim/combine/cmb.py`, `sim/combine/mkmrc_patch_gen.py`, `sim/hook_m7pick/s2_mrc.h`. This is a parked experiment (too slow on the radio-side processor); see `notes/combine-1208.md`. |
| esp-sdr-zephyr | cyber-murmel | GPL-3.0-or-later (SPDX lines in its sources, checked 2026-12-09) | https://github.com/cyber-murmel/esp-sdr-zephyr | Base of the ESP32-S3 test transmitter (`transmitter/`); `sim/bars_gen.h` and `sim/bars_gen_sim.c` are the shared generator. Its DAC-loop behaviour is cited in `notes/sim-findings.md`. |
| AnalogAscention | abdukir | GPL-3.0-or-later (LICENSE file; README says "3.0 or later") | https://github.com/abdukir/AnalogAscention | Idea only (gap coast through a known hole, `notes/research/gap-tolerant-decode.md`); mentioned in a comment in `sim/s2_sdr_daemon_fix32.c`. No code copied. |
| kepyur | gilankpam | GPL-2.0 (LICENSE, "version 2") | https://github.com/gilankpam/kepyur | Thread layout idea only (capture thread / demod thread, double buffer), credited in a comment in the daemons `sim/s2_sdr_daemon_fix9.c` onward. No code copied. |
| toolya | grom-labs | AGPL-3.0 (GitHub licence field, checked 2026-12-09) | https://github.com/grom-labs/toolya | Used as a tool to get adb access; no code copied (it is only named in notes). |
| tinkerglass | tinkerglass-org | AGPL-3.0 | https://github.com/tinkerglass-org/tinkerglass | Used as a tool for adb access on firmware 01.00.1600; its control link is referenced in `notes/live-view-speed.md`. No code copied. |
| DJI-Googles-3-RE-ANALOG | Cloud-121 | no licence file | https://github.com/Cloud-121/DJI-Googles-3-RE-ANALOG | Ideas and the scan-slot flag words used in our radio start-up and slot tests (`notes/radio-gate.md`, `tools/live_fix14_slot.py`); neither removed the cycle on our unit. No code copied. |
| hacktv, ld-decode | fsphil; ld-decode team | ld-decode GPL-3.0; hacktv GPL-3.0 per its Codeberg home (not re-checked) | https://github.com/fsphil/hacktv, https://github.com/happycube/ld-decode | Method only: V-sync found from a train of broad pulses (decoder fix 5, comment in `sim/fm_cvbs_demod_fix5.c` onward). Our own code. |
| Other leads | kaboom748/ESP-AnalogTV, sjunger/esp32-sdr-trx and others | see each note | see `notes/research/` | Read for ideas and cited in the notes where used. No code copied. |
| CMSIS (core_cm7.h) | ARM Limited | Apache-2.0 | https://github.com/ARM-software/CMSIS_5 | The data-cache invalidate routine (`SCB_InvalidateDCache_by_Addr`), credited in comments in `sim/hook_m7fast/`, `sim/hook_m7pick/`, `sim/hook_m7pick2/` and later add-ons. |
| Zephyr RTOS | Zephyr Project | Apache-2.0 | https://github.com/zephyrproject-rtos/zephyr | Operating system the test transmitter (`transmitter/`) builds on; not copied into this repository. |
| LZ4 block format | Yann Collet | library BSD-2-Clause (programs GPL-2.0); format description only, no code used | https://github.com/lz4/lz4 | Format only; our own encoder in `tools/canvas_tx/odji_canvas_tx.c`. |

## Licence of this repository

The repository as a whole is released under **GPL-3.0-or-later** (see `LICENSE`, the official GPL-3.0 text). Code taken from other projects keeps its own notice: MIT files (OpenDJI, AnalG3N, SlayMedia ideas) keep their MIT credit/SPDX lines, and MIT code can be combined with GPL-3.0 code; the combined work is then distributed under the GPL-3.0. Parts derived from esp-sdr-zephyr (GPL-3.0-or-later) keep that licence. Apache-2.0 code (CMSIS) can be used in GPL-3.0 works. The three triversity-derived files are GPL-3.0-only (as upstream); GPL-3.0-only and GPL-3.0-or-later code combine fine, and a build that includes them is distributed under GPL-3.0. Idea-only mentions (AnalogAscention, kepyur) carry no copying, but keep the credit.

## Owner
The project owner stays anonymous.

