#!/bin/bash
# start their daemon + bridge on the goggles (volatile). Expects their binaries already pushed. Separate adb calls: a pkill pattern must not sit in the same command line as the names it kills.
adb shell "pkill -f [s]hm2canvas; pkill -f [s]2_sdr_daemon; sleep 1; rm -rf /data/local/tmp/odji/tmp-*"
adb shell "sh /data/local/tmp/odji/s2_rf_switch.sh revert 2>&1 | tail -5"
adb shell ": > /data/local/tmp/odji/sdr-daemon.log; setsid nohup /data/local/tmp/s2_sdr_daemon --daemon > /data/local/tmp/odji/sdr-daemon.log 2>&1 < /dev/null &"
sleep 3
adb shell "echo set-mode analog freq 5584 >> /data/local/tmp/odji/analog.cmd; setsid nohup /data/local/tmp/shm2canvas /data/local/tmp/odji/sdr-canvas.bin > /data/local/tmp/odji/bridge.log 2>&1 < /dev/null &"
sleep 1
adb shell "ps -A | grep -E \"s2_sdr|shm2c\""
