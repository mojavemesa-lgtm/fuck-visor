Copied from the working log on 2026-12-09.

# despike-build-1209: AnalG3N click despiker in the live daemon (fix32), build only (2026-12-09)
NOT run on the goggles (another helper had them). Host replay done.

## What
- Daemon `fix32` = fix30mrc + AnalG3N outlier-gated 3-tap median FM click despiker (MIT, yi5/AnalG3N sdr/fm_cvbs_demod.c d624f1d lines 205-240; credit + SPDX line kept in sim/fm_cvbs_demod_fix32.c). Post-filter NOT ported.
- Binary: bin/s2_sdr_daemon.fix32, (private working log) sha256 66134007c3b6cdb6b25a3174fe3354dc32d9b940679d0a64a2867944c3904950 (built by sim/build32.sh; clang aarch64, no warnings).
- Source: sim/s2_sdr_daemon_fix32.c (copy of fix30mrc + set-despike + counters), sim/fm_cvbs_demod_fix32.{c,h} (copy of fix9 decoder + despiker). Arithmetic identical to the sim copy; only differences: despiker history lives in the decoder struct (the daemon decodes on parallel slots; the sim used statics), the unused click_rate variable is dropped, the scorer probe buffers exist only with -DAG_PROBE (host).
- DEFAULT ON (`ag_despike_on = 1`). One-line undo: `set-despike off` (no restart). Undo of the build: `FIXV=fix30mrc ...` / the old swap line below. swap_daemon.sh backup: tools/swap_daemon.sh.bak-20261209b (revert: cp it back).
- tools/swap_daemon.sh: new `FIXV=<name>` env (replaces the daemon argument; unset = unchanged, default untouched). fix32 gets the same hook/amask handling as fix30 (m7pick-settlegap blob, mask 0x04). tools/test_swapfast.sh still ALL PASS.

## Host replay (sim/despike/build.sh, replay_ds; new decoder code, 88 dumps iq_run9 + iq_run11, 61 decoded, 27 gated)
| | spikes (cmb.spikes runs, sum of 61) | despiker replaced samples |
|--|--|--|
| despike OFF (ds=0) | 305,668 (pre = post) | 0 |
| despike ON  (ds=1) | 158,291 post (pre 305,668) = -48.2 % | 315,451 |
- OFF rows = identical to the sim's res_d0p0.tsv (all columns except timing). ON rows: spk_pre/spk_post/mods identical for all 88 rows to res_d1p0.tsv; lln_y differs by 0.01 on 4 rows (float rounding, compiler contraction). Sim claim "48 %" reproduced.
- x86 decode time per window, median: off 4.7 ms, on 5.3 ms (sim said 4.8 -> 7.6 incl. probe stores). Goggles cost unmeasured: see the counters.

## Runtime switch + counters (peek.txt)
`set-despike on|off|status` appended to analog.cmd; reply is one line in peek.txt:
`despike on=1 bench_us_per_245760=N bench_mods=M mods_total=.. win_off=.. win_on=.. dem_us_sum_off=.. dem_us_sum_on=.. dem_us_last_off=.. dem_us_last_on=..`
- bench_us_per_245760 = the despiker alone on the A55 over one field window (245,760 samples) of a fixed noise+click test signal, timed every `status` call (the despiker's real cost per field; sim estimate ~2000 us). It stalls the main loop that long, once per status.
- win_*/dem_us_*: windows decoded with despike off/on and their demod time sums (us) since the daemon started (mixed raw/radio windows, so compare means only within one run; the diff of dem_us_sum/win between off and on is the whole-decoder cost). mods_total = samples replaced.

## Sender commands (host, goggles via adb; same style as set-mrc)
    adb shell "echo 'set-despike status' >> <daemon command file on the goggles>"; sleep 3; adb shell "grep despike <daemon log on the goggles> | tail -2"
    ... 'set-despike on' / 'set-despike off' likewise (each also prints a status line).

## Live test steps (later; ONE bring-up; ESP stays on air at gain 17; never 'bars stop'; never tools/live_fps_now.py)
1. Swap: `FIXV=fix32 AMASK=0x04 tools/swap_daemon.sh` (or `tools/swap_daemon.sh --std fix32`; hook blob settlegap; default HOOK_VARIANT). Start state is despike ON.
2. `set-despike status` -> note bench_us_per_245760 and the counters (baseline row).
3. 3 min ON: sample 6 x 30 s (seq/s via scratch/mrc-live/fps.sh, the read-only probe, or the canvas seq), count visible clicks (screen / same capture method each time) and stalls; `set-despike status` at the end.
4. `set-despike off`, same 3 min, same measurements, `set-despike status` at the end. No re-bring-up between.
5. Compare: clicks, decoder fps (seq/s), stalls, bench_us_per_245760 and dem_us_sum/win on vs off. Expect: clicks about halved, fps unchanged (cost est. ~2 ms of a ~45 ms field). If bench_us_per_245760 is above ~5000, or fps drops by more than noise, leave it OFF (`set-despike off`).
6. Undo: `set-despike off` (instant), or `AMASK=0x04 HOOK_VARIANT=settlegap tools/swap_daemon.sh --std fix30`.

Reused/Adapted/New: Reused sim/branch_analg3n despiker and replay_ag.c, build30mrc.sh, set-mrc command pattern; Adapted decoder (state into struct), swap_daemon.sh (FIXV, fix32 cases); New: set-despike, counters, bench helper, sim/despike/build.sh.
Files made: bin/s2_sdr_daemon.fix32 (private working log) - goggles daemon - kept (not run live) | sim/s2_sdr_daemon_fix32.c, sim/fm_cvbs_demod_fix32.{c,h}, sim/build32.sh - sources and build - kept | sim/despike/{replay_ds.c,build.sh} - host replay - kept | (private working folder) - replay rows - kept
