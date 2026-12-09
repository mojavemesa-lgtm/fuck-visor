Copied from the working log on 2026-12-09.

# AnalG3N vs upstream OpenDJI (compare only, 2026-12-09)

Fork point: 222125d "docs: add the contributing policy" (upstream main at merge time; merge commit 9ffab9e in fork).
Fork HEAD: d624f1d. Fork has 46 commits total; ~20 of its own after the fork point.
Upstream is 1 commit ahead of the fork point: f528130 "fix(mods): validate ELF libraries before any device I/O" (NOT in the fork).
Result of `git diff --stat -M 222125d..HEAD`: 102 files changed (75 added, 27 modified, 0 removed), +21931 / -4061 lines.
Numbers below are +added/-deleted lines. [c739df3] = file touched by commit "feat(v9.0): rework low-latency video pipeline end-to-end and rebrand to AnalG3N" (67 files, +10201/-3445).

## Root
- CHANGELOG.md (private working log) [c739df3] M +17/-1 - new v9.0/AnalG3N entries.
- README.md [c739df3] M +146/-72 - rewritten as AnalG3N README (badges, fork notice, install, benchmarks).
- .gitignore M +5 - extra ignore rules.
- .github/workflows/test.yml M +13/-5 - CI runs more host tests (new mods/sdr tests).

## tools/
- tools/g3_mirror.py [c739df3] A +1316 - PC live screen mirror / MP4 recorder reading the goggles MJPEG stream (127.0.0.1:5900 via adb forward) from mod_display_hook.

## installer/ (all new: one-click PC installer for Goggles 3 analog FPV)
- installer.py [c739df3] A +1440 - cross-platform installer (DUML root, SELinux permissive via toolya, push payload, recovery).
- install.sh [c739df3] A +31, install.bat A +33, Install_Analog_FPV.command A +6 - launchers (Linux/Windows/macOS).
- uninstall.sh [c739df3] A +17, uninstall.bat A +7, Uninstall_Analog_FPV.command A +11 - uninstall launchers.
- build_payload.sh [c739df3] A - rebuilds the prebuilt payload from source.
- README.txt [c739df3] A +131 - install/repair/restore guide.
- backups/.gitkeep A - empty placeholder folder.
- payload/ (prebuilt binaries, no source diff, sizes in bytes):
  - b.so 3600 (boot hook), libodji_loader.so 19864, die_probe 26352, test_dlopen_gps 6808 - A
  - s2_sdr_daemon 290464, s2_usb3_ctl 25184, s2_ap_hook.bin 13819, s2_ap_hook_g3.bin 15587 - A (SDR daemon and Sparrow2 firmware hooks)
  - mods/mod_analog_menu.so 81592, mod_background.so 12816, mod_cal_hide.so 18440, mod_display_hook.so 38952, mod_input_guard.so 14640, mod_sdr_view.so 39536, mod_sounds.so 27680, mod_switch_aircraft.so 13016 - A
  - odji_boot.sh 171 lines, s2_rf_switch.sh 449 lines (16617 B), uninstall.sh - A scripts copied from sdr/
  - themes/{dji-dark,ember,ice,kestrel,mono,violet}/{bg.ppm,theme.json}, themes/night-green/theme.json - A menu themes
  - bg/analg3n_{carbon,horizon,night_grid,obsidian,radar,topo,topo_clean}.jpg - A wallpapers
  (payload files touched by c739df3: nearly all the .so/.bin/daemon/die_probe/loader/b.so, 7 bg jpgs, odji_boot.sh, night-green theme.json)

## sdr/ (SDR / analog demod daemon and Sparrow2 firmware hooks)
- fm_cvbs_demod.c [c739df3] M +3877/-154 - FM-to-composite-video decoder: full-field TBC, 2D PAL comb, burst lock, NEON, rolling half-field TBC, 3-core line analysis.
- fm_cvbs_demod.h [c739df3] M +129/-55 - new decoder API (slice TBC function, mode flags).
- s2_sdr_daemon.c [c739df3] M +2240/-456 - daemon: field-FM capture loop, quality/fast/B&W/raw modes, 4:3/16:9 canvas, lock-free baseband ring, futex wakeups.
- s2_ap_hook.c [c739df3] M +1569/-228 - Sparrow2 M7 hook: NEON/Thumb-2 demod, bigger async USB3 TX ring (32x8 KiB), warm-DMA headers, antenna/gain.
- s2_usb3_ctl.c [c739df3] M +167/-105 - USB3 control tool updates (RX gain, antenna select).
- s2_ap_hook.ld M +1/-1 - linker script tweak.
- build.sh [c739df3] M +39/-15 and die-usb/build.sh [c739df3] M +2/-1 - build script updates.
- odji_analog_start.sh [c739df3] M +146/-125 - analog start script rewritten.
- dvr_mjpeg.h [c739df3] A +517 - MJPEG encoder/DVR header for the daemon.
- atan2_6x6_itcm.h A +259 - fast atan2 lookup for the firmware ITCM.
- odji_boot.c A +157 (freestanding /vendor/odji/b.so boot hook), odji_boot.sh [c739df3] A +171 (self-healing watchdog launcher), odji_uninstall.sh A +34
- s2_rf_switch.sh A +449 - RF switch / mode control script.
- test_fm_cvbs.c [c739df3] M +123/-7, test_dvr_mjpeg.c [c739df3] A +63, test_dlopen_gps.c A +29 - host tests.
- README.md M +3 - small doc note.

## mods/
- Makefile [c739df3] M +20/-6 - builds the new mods.
- mods/analog-menu/analog_menu.c [c739df3] M +2089/-2065 - near full rewrite: 2-tab glassmorphic Quick HUD, theme picker, video-mode pills, gain slider, flicker-free double buffering.
- mods/analog-menu/log_cleaner.h [c739df3] A +184 - log cleanup helper.
- mods/analog-menu/test_analog_menu.c [c739df3] M +450/-462 - tests follow rewrite.
- mods/analog-menu/themes/night-green/theme.json A +13 - new theme.
- mods/analog-menu/wallpapers/analg3n_{carbon 391625 B, horizon 57286, night_grid 208705, obsidian 47970, radar 107782, topo 412284, topo_clean 412606}.jpg A - wallpapers.
- mods/background/background.c M +9/-2 - small fix (wallpaper handling).
- mods/cal-hide/{cal_hide.c +370, test_cal_hide.c +71, test_host.sh +9} [c739df3] A - new mod: hide the O4 "Camera Calibration" banner after 15 s.
- mods/display-hook/display_hook.c [c739df3] M +1062/-44 - adds opt-in MJPEG screen stream (127.0.0.1:5900) and display push changes.
- mods/display-hook/mjpeg_enc.h [c739df3] A +519 - MJPEG encoder.
- mods/display-hook/test_display_hook.c [c739df3] M +210/-4 - tests.
- mods/input-guard/input_guard.c [c739df3] M +125/-50, test_input_guard.c M +11/-1 - input handling changes.
- mods/sdr-view/sdr_view.c [c739df3] M +1299/-47 and test_sdr_view.c M +89/-11 - SDR viewer: new modes, /vendor/odji path, HUD hooks.
- mods/sounds/sounds.c [c739df3] M +717/-100 and test_sounds.c M +85/-44 - sound mod extended.
- mods/switch-aircraft/{switch_aircraft.c +325, README.md +9, build.sh +6, mod.json +8} [c739df3 for .c] A - new mod: native "Analog FPV" row in Status > Switch Aircraft menu (writes set-mode to analog.cmd).

## Commit c739df3 (v9.0) - 67 files
Touched: CHANGELOG, README; installer/{README.txt,build_payload.sh,install.sh,installer.py,uninstall.sh}; all installer/payload binaries (b.so, loader, die_probe, 8 mods, s2_* bins, daemon, usb3_ctl), odji_boot.sh, 7 bg jpgs, night-green theme; mods/Makefile, analog_menu(.c,test,log_cleaner.h, theme, 7 wallpapers), background.c, cal_hide(+test+host.sh), display_hook(+mjpeg_enc.h+test), input_guard(+test), sdr_view(+test), sounds(+test); sdr/{build.sh,die-usb/build.sh,dvr_mjpeg.h,fm_cvbs_demod.c/.h,odji_analog_start.sh,odji_boot.sh,s2_ap_hook.c,s2_sdr_daemon.c,test_dvr_mjpeg.c,test_fm_cvbs.c}; tools/g3_mirror.py.
Biggest in that commit: analog_menu.c +1768/-1777, g3_mirror.py +1316, display_hook.c +1030/-48, s2_sdr_daemon.c +1018/-267, fm_cvbs_demod.c +733/-192, sounds.c +717/-100.
Message summary: Sparrow2 M7->USB3->daemon->OLED pipeline rework (32x8KiB TX ring, rolling half-field TBC, lock-free 1 MiB baseband ring with futex wakeups, NEON blit), plus rebrand.

## Later fork commits (after c739df3)
b231328/b606433 README docs; 21049ed wallpaper pruning/self-heal on upgrade; d624f1d installer verifies live SELinux state via ADB.
