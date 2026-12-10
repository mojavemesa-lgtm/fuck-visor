#!/bin/bash
# Restart the PC desktop window "Goggles 3 analog - live" (tools/live_view.py) on display :0, e.g. after editing it.
# Usage: tools/restart_live_view.sh      (run on the PC, or: ssh pc ~/free-visor/tools/restart_live_view.sh)
# Undo: none needed; closing the window is harmless, goggles-stream keeps running.
P=$(pgrep -f "[l]ive_view.py" | head -1)
[ -n "$P" ] && kill "$P" && sleep 1
cd ~ || exit 1
DISPLAY=:0 XAUTHORITY="$HOME/.Xauthority" XDG_RUNTIME_DIR=/run/user/$(id -u) \
  DBUS_SESSION_BUS_ADDRESS=unix:path=/run/user/$(id -u)/bus \
  setsid nohup /usr/bin/python3 "$HOME/free-visor/tools/live_view.py" >/tmp/live_view.out 2>&1 < /dev/null &
sleep 4
if pgrep -f "[l]ive_view.py" >/dev/null; then echo "live view running (log /tmp/live_view.out)"; else echo "live view FAILED to start:"; tail -5 /tmp/live_view.out; exit 1; fi
