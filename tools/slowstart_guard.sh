#!/bin/bash
# slowstart_guard.sh run SWAP_SCRIPT [swap args...]   - start-up wrapper (called by swap_daemon.sh itself, see its top)
# slowstart_guard.sh judge [key=value ...]            - judge the daemon that is running now, log one line, no redo (test harness)
# BANDAID for the "slow start" (about 1 in 3 radio start-ups lock at ~20 % instead of ~97 %, until the next full start-up).
# Cause not known (notes/research/slowstart-tests-txoff-memwindow-1209.md); see notes/BANDAID-slowstart.md for what this does and how to read the log.
#
# Detection = the daemon's own numbers in analog.status: share of radio frames that locked (demod_radio_locked / demod_radio_frames, delta
# over a 5 s window) and signal_db. This is also how earlier tests labelled GOOD (>= 85 %) and SLOW (<= 60 %) starts; the independent
# I/Q fingerprint (tools/txoff_fp.py) is only used offline to cross-check (tools/slowstart_fptest.sh).
# Log on the goggles (append-only, /data survives reboots): /data/local/tmp/slowstart.log ; pull with tools/slowstart_pull.sh
T=$(dirname "$(readlink -f "$0")"); REPO=$T/..
CONF_MODE=$(sed -n 's/^MODE=//p' "$T/slowstart.conf" 2>/dev/null | tail -1)
MODE=${SLOWSTART:-${CONF_MODE:-redo}}
GLOG=/data/local/tmp/slowstart.log
SIG_MIN=-55        # GUARD: signal_db above this = a transmitter is present (tx on = -38, tx off = -65 measured 2026-12-09); at or below = "no signal, unjudged"
GOOD_MIN=85        # % locked: >= this = good start (same label as the 12-09 tests)
SLOW_MAX=60        # % locked: <= this = slow-start candidate (same label as the 12-09 tests)
WIN=5              # seconds per measuring window
SETTLE=${SLOWSTART_SETTLE:-3}   # seconds after the start-up returns, before the first window
MAXWIN=4           # GUARD: at most 4 windows (~20 s) before the verdict is UNSURE (no redo on UNSURE, it is logged)
MAXREDO=3          # GUARD: cap on redos in a row; see the GAVE UP branch (brief 2026-12-09)

sample(){  # -> "frames locked signal_db amp noise uptime"  (one adb call), empty on failure
  adb shell 'grep -E "^(demod_radio_frames|demod_radio_locked|signal_db|burst_amp2_e4|burst_noise2_e4|uptime_s)=" /data/local/tmp/odji/analog.status' 2>/dev/null \
   | tr -d '\r' | awk -F= '{v[$1]=$2} END{ if(v["demod_radio_frames"]!="") print v["demod_radio_frames"],v["demod_radio_locked"],v["signal_db"],v["burst_amp2_e4"],v["burst_noise2_e4"],v["uptime_s"]}'
}
logline(){  # append one line to the goggles log; fall back to a PC file if the goggles do not take it
  local l="$1"; echo "SLOWSTART: $l"
  adb shell "echo '$l' >> $GLOG" >/dev/null 2>&1 || { mkdir -p "$REPO/logs"; echo "$l" >> "$REPO/logs/slowstart-pcfallback.log"; echo "SLOWSTART: WARNING goggles log not writable, line kept in logs/slowstart-pcfallback.log"; }
}
meta(){ BOOT=$(adb shell 'cut -c1-8 /proc/sys/kernel/random/boot_id' 2>/dev/null | tr -d '\r\n'); VER=$(adb shell 'cat /data/local/tmp/analog_version 2>/dev/null' | tr -d '\r\n '); }

# Temperature: the goggles have no /sys/class/thermal zones; the readable sensors are the SoC on-chip monitor (omc) points, in milli-degrees C.
# soc_t0_c = omc temp0 (hottest point, ~50 C idle), soc_t4_c = omc temp4 (coolest point, ~46 C idle). Read-only, one adb call. Blank/"-" = unreadable.
OMC=/sys/devices/platform/soc/f8100000.apb/f8046000.omc   # on-chip temperature monitor, files temp0..temp4 in milli-degrees C
readtemp(){  # -> "soc_t0_c=49.7 soc_t4_c=46.3" (degrees C, 1 decimal)
  local t; t=$(adb shell "cat $OMC/temp0 $OMC/temp4" 2>/dev/null | tr -d '\r' | awk 'NF==1 && $1+0>0 {a[n++]=$1} END{ if(n==2) printf "soc_t0_c=%.1f soc_t4_c=%.1f", a[0]/1000, a[1]/1000 }')
  TEMPS=${t:-soc_t0_c=- soc_t4_c=-}
}

# judge -> sets VERDICT (GOOD|SLOW|UNSURE|NOSIGNAL|NOFRAMES|NODATA) and the value strings
judge(){ judge_core; readtemp; }   # temperature is taken at the moment the start-up is judged (after the verdict is known)
judge_core(){
  VERDICT=NODATA; LOCKS=; LPS=; FPS=; SIG=; AMP=; NOI=; NW=0; local prev= cur nslow=0
  sleep "$SETTLE"; prev=$(sample)
  while [ $NW -lt $MAXWIN ]; do
    [ -z "$prev" ] && { VERDICT=NODATA; return; }
    sleep "$WIN"; cur=$(sample); [ -z "$cur" ] && { VERDICT=NODATA; return; }
    NW=$((NW+1))
    read -r L P <<<"$(echo "$prev $cur" | awk -v w="$WIN" '{df=$7-$1; dl=$8-$2; printf "%.1f %.1f,%.1f", (df>0?100*dl/df:-1), dl/w, df/w}')"
    LOCKS="$LOCKS${LOCKS:+,}$L"; LPS=${P%,*}; FPS=${P#*,}; SIG=$(echo "$cur" | cut -d' ' -f3); AMP=$(echo "$cur" | cut -d' ' -f4); NOI=$(echo "$cur" | cut -d' ' -f5)
    # no transmitter = no verdict
    if awk -v s="$SIG" -v m="$SIG_MIN" 'BEGIN{exit !(s+0 <= m)}'; then VERDICT=NOSIGNAL; return; fi
    if awk -v f="$FPS" 'BEGIN{exit !(f+0 < 5)}'; then VERDICT=NOFRAMES; return; fi
    if awk -v l="$L" -v g="$GOOD_MIN" 'BEGIN{exit !(l+0 >= g)}'; then VERDICT=GOOD; return; fi   # first good window = good start
    if awk -v l="$L" -v s="$SLOW_MAX" 'BEGIN{exit !(l+0 <= s)}'; then nslow=$((nslow+1)); else nslow=0; fi
    [ $nslow -ge 2 ] && { VERDICT=SLOW; return; }   # two slow windows in a row = sure
    prev=$cur
  done
  VERDICT=UNSURE
}
fmt(){ # ATTEMPT ACTION [extra]
  echo "ts=$(date +%Y-%m-%dT%H:%M:%S) boot=$BOOT run=$RUN attempt=$1 ver=${VER:-none} mode=$MODE verdict=$VERDICT action=$2 lock=${LOCKS:--} locked_s=${LPS:--} frames_s=${FPS:--} sig_db=${SIG:--} amp_e4=${AMP:--} noise_e4=${NOI:--} windows=$NW $TEMPS${3:+ $3}"; }

case "$1" in
judge) shift; RUN=${RUN:-$(date +%s)}; meta; judge; logline "$(fmt 1 none "judgeonly=1 $*")"; echo "VERDICT=$VERDICT"; [ "$VERDICT" = SLOW ] && exit 3; exit 0;;
run) shift; SWAP=$1; shift ;;
*) echo "usage: slowstart_guard.sh run SWAP_SCRIPT args | judge [k=v..]" >&2; exit 2;;
esac

RUN=$(date +%s); attempt=0; redos=0; rc=0
while :; do
  attempt=$((attempt+1))
  SS_INNER=1 bash "$SWAP" "$@"; rc=$?
  meta
  if [ $rc -ne 0 ]; then VERDICT=STARTFAIL; LOCKS=; NW=0; readtemp; logline "$(fmt $attempt none "rc=$rc")"; exit $rc; fi
  judge
  INJ=
  if [ -n "$SLOWSTART_FORCE_SLOW" ] && [ $attempt -le "$SLOWSTART_FORCE_SLOW" ]; then INJ="inj=1(real=$VERDICT)"; VERDICT=SLOW; fi   # TEST ONLY: pretend the first N attempts were slow
  case $VERDICT in
   SLOW)
     if [ "$MODE" = log ]; then logline "$(fmt $attempt logonly "$INJ")"; break; fi
     if [ $redos -ge $MAXREDO ]; then   # GUARD: at most 3 redos in a row, then carry on with the picture as it is
       logline "$(fmt $attempt GAVEUP "$INJ")"; echo "SLOWSTART: ########## GAVE UP: still slow after $MAXREDO redos, carrying on with the picture as it is ##########"; break; fi
     logline "$(fmt $attempt redo "$INJ")"; redos=$((redos+1))
     # BANDAID: redo the full start-up (same path as a manual restart) because ~1 in 3 start-ups come up slow for an unknown cause; see notes/BANDAID-slowstart.md
     echo "SLOWSTART: slow start detected (lock $LOCKS %), redo $redos of $MAXREDO"; continue;;
   NOSIGNAL) logline "$(fmt $attempt none "unjudged=nosignal $INJ")"; echo "SLOWSTART: no signal, unjudged"; break;;
   *) logline "$(fmt $attempt none "$INJ")"; break;;
  esac
done
exit 0
