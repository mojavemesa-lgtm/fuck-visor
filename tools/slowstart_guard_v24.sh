#!/bin/bash
# v2.4 guard = tools/slowstart_guard_v23.sh (pinned, untouched) + (1) the early check is tools/slowstart_early_v24.sh (ANT0 limit G0MAX) via SS_EARLY_SCRIPT, (2) after the late judge it pushes and starts
#   tools/antpicker_g.sh on the goggles (PICKER=on|watch|off in tools/slowstart.conf; no PICKER line or off = no picker; env SLOWSTART_PICKER overrides once). See notes/research/v2.4-install-1209.md.
# slowstart_guard.sh run SWAP_SCRIPT [swap args...]   - start-up wrapper (called by swap_daemon.sh itself, see its top)
# slowstart_guard.sh judge [key=value ...]            - judge the daemon that is running now, log one line, no redo (test harness)
# BANDAID for the "slow start" (about 1 in 5 radio start-ups lock at ~20 % instead of ~97 %, until the next full start-up).
# Cause not known (notes/research/slowstart-tests-txoff-memwindow-1209.md); see notes/BANDAID-slowstart.md for what this does and how to read the log.
#
# Detection = the daemon's own numbers in analog.status: share of radio frames that locked (demod_radio_locked / demod_radio_frames, delta
# over a 5 s window) and signal_db. This is also how earlier tests labelled GOOD (>= 85 %) and SLOW (<= 60 %) starts; the independent
# I/Q fingerprint (tools/txoff_fp.py) is only used offline to cross-check (tools/slowstart_fptest.sh).
# Log on the goggles (append-only, /data survives reboots): /data/local/tmp/slowstart.log ; pull with tools/slowstart_pull.sh
T=$(dirname "$(readlink -f "$0")"); REPO=$T/..
CONF_MODE=$(sed -n 's/^MODE=//p' "$T/slowstart.conf" 2>/dev/null | tail -1)
MODE=${SLOWSTART:-${CONF_MODE:-redo}}
CONF_ANTSWEEP=$(sed -n 's/^ANTSWEEP=//p' "$T/slowstart.conf" 2>/dev/null | tail -1)
CONF_PICKER=$(sed -n 's/^PICKER=//p' "$T/slowstart.conf" 2>/dev/null | tail -1)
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

# Antenna sweep (2026-12-09, live round): on a SLOW start, before any redo, hold each of the four antennas for one lock window
# and log lock% + signal, then put the default antenna back and read it back. Question: all antennas slow, or is one clean?
# Mask bit n = antenna ANT n (daemon fix35: ANT2 = 0x04 is the standard; 0x01 ANT0, 0x02 ANT1, 0x04 ANT2, 0x08 ANT3). Log names: a0..a3 = ANT0..ANT3.
ACMD=/data/local/tmp/odji/analog.cmd; APEEK=/data/local/tmp/odji/peek.txt   # daemon command file; daemon answers "amask applied to capture request = 0x.." in peek.txt
DEFMASK=${AMASK:-0x04}   # default antenna mask put back after the sweep (swap_daemon.sh standard = 0x04)
ASETTLE=1                # seconds after set-amask before the 5 s window
amask_read(){ adb shell "grep 'amask applied' $APEEK | tail -1" 2>/dev/null | tr -d '\r' | sed 's/.*= //'; }
amask_set(){ adb shell "echo 'set-amask $1' >> $ACMD" >/dev/null 2>&1; }
ant_window(){  # ant_window MASK -> sets ALOCK ASIG for one settle + one WIN window
  local a b; amask_set "$1"; sleep "$ASETTLE"; a=$(sample); sleep "$WIN"; b=$(sample); ALOCK=-; ASIG=-
  [ -n "$a" ] && [ -n "$b" ] && { ALOCK=$(echo "$a $b" | awk '{df=$7-$1; dl=$8-$2; if(df>0) printf "%.0f", 100*dl/df; else print "-"}'); ASIG=$(echo "$b" | cut -d' ' -f3); }
}
antsweep(){  # -> ANTSW="antsweep a0=..% a1=..% a2=..% a3=..% sig=..,..,..,.. restore=ok|FAILED [hold30 aN=..]"
  local i m L= S= clean= best=-1 want
  echo "SLOWSTART: antenna sweep (slow start): ANT0..ANT3, ~$((4*(ASETTLE+WIN)+4)) s"
  for i in 0 1 2 3; do m=$((1<<i)); ant_window "$m"; L="$L a$i=${ALOCK}%"; S="$S${S:+,}$ASIG"
    if [ "$ALOCK" != - ] && [ "$ALOCK" -ge "$GOOD_MIN" ] && [ "$ALOCK" -gt "$best" ]; then best=$ALOCK; clean=$i; fi; done
  ANTSW="antsweep$L sig=$S"
  if [ -n "$clean" ] && [ "${SLOWSTART_HOLD30:-on}" != off ]; then   # one clean antenna: does it stay clean for 30 s (6 windows)?
    local H= k; amask_set $((1<<clean)); sleep "$ASETTLE"; local a b
    for k in 1 2 3 4 5 6; do a=$(sample); sleep "$WIN"; b=$(sample); H="$H${H:+,}$(echo "$a $b" | awk '{df=$7-$1; dl=$8-$2; if(df>0) printf "%.0f", 100*dl/df; else print "-"}')"; done
    ANTSW="$ANTSW hold30_a$clean=$H"
  fi
  amask_set "$DEFMASK"; sleep 2; want=$(printf '0x%08x' $((DEFMASK)))
  [ "$(amask_read)" = "$want" ] || { amask_set "$DEFMASK"; sleep 2; }   # one retry, then check again
  if [ "$(amask_read)" = "$want" ]; then ANTSW="$ANTSW restore=ok"; else ANTSW="$ANTSW restore=FAILED"; echo "SLOWSTART: WARNING default antenna mask $DEFMASK not read back after the sweep"; fi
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
  echo "ts=$(date +%Y-%m-%dT%H:%M:%S) boot=$BOOT run=$RUN attempt=$1 ver=${VER:-none} mode=$MODE verdict=$VERDICT action=$2 lock=${LOCKS:--} locked_s=${LPS:--} frames_s=${FPS:--} sig_db=${SIG:--} amp_e4=${AMP:--} noise_e4=${NOI:--} windows=$NW $TEMPS${3:+ $3}${EI:+ $EI}"; }

case "$1" in
judge) shift; RUN=${RUN:-$(date +%s)}; meta; judge; logline "$(fmt 1 none "judgeonly=1 $*")"; echo "VERDICT=$VERDICT"; [ "$VERDICT" = SLOW ] && exit 3; exit 0;;
run) shift; SWAP=$1; shift ;;
*) echo "usage: slowstart_guard.sh run SWAP_SCRIPT args | judge [k=v..]" >&2; exit 2;;
esac

RUN=$(date +%s); attempt=0; redos=0; rc=0
# v2.4: stop the picker of the previous start before the daemon is torn down (else it sees the lock fall during the swap and runs a pointless scan). Only if its pid file exists.
adb shell "[ -f /data/local/tmp/odji/picker.pid ] && [ -f /data/local/tmp/antpicker_g.sh ] && /sbin/busybox sh /data/local/tmp/antpicker_g.sh off" >/dev/null 2>&1
export SS_EARLY_SCRIPT=slowstart_early_v24.sh   # v2.4: early check with the per-antenna ANT0 limit (swap_daemon.sh runs this name instead of slowstart_early.sh)
# v23 (EARLY check, notes/research/slowstart-early-1209.md): the swap script runs tools/slowstart_early.sh before the daemon starts; exit 4 = early SLOW
EARLY=${SLOWSTART_EARLY:-log}; [ "$MODE" = log ] && [ "$EARLY" != switch ] && EARLY=log   # guard in log mode never redoes, so the early check only logs too (switch still switches the antenna: that is not a redo)
SS_EARLY_NOREDO=; [ "$MODE" = log ] && SS_EARLY_NOREDO=1; export SS_EARLY_NOREDO   # log mode + switch: if no antenna passes, early.sh does not exit 4, the daemon starts on ANT2 and the late judge measures
export SS_EARLY_FILE=$(mktemp) SS_EARLY_AMASK_FILE=$(mktemp); trap 'rm -f "$SS_EARLY_FILE" "$SS_EARLY_AMASK_FILE"' EXIT
while :; do
  attempt=$((attempt+1))
  : > "$SS_EARLY_FILE"; : > "$SS_EARLY_AMASK_FILE"; E=$EARLY; [ $redos -ge $MAXREDO ] && E=log   # GUARD: after MAXREDO redos the last attempt cannot exit early
  SLOWSTART_EARLY=$E SS_INNER=1 bash "$SWAP" "$@"; rc=$?
  meta; EI=$(cat "$SS_EARLY_FILE" 2>/dev/null)
  SWMASK=$(cat "$SS_EARLY_AMASK_FILE" 2>/dev/null); [ -n "$SWMASK" ] && DEFMASK=$SWMASK   # early switch picked another antenna: an antsweep restore must go back to THAT mask, not to 0x04
  if [ $rc -eq 4 ]; then   # early SLOW, daemon never started: redo at once (counts toward MAXREDO)
    VERDICT=SLOW; LOCKS=; NW=0; readtemp; logline "$(fmt $attempt redo "early_redo=1")"; redos=$((redos+1))
    echo "SLOWSTART: early slow start detected ($EI), redo $redos of $MAXREDO"; continue; fi
  if [ $rc -ne 0 ]; then VERDICT=STARTFAIL; LOCKS=; NW=0; readtemp; logline "$(fmt $attempt none "rc=$rc")"; exit $rc; fi
  judge
  INJ=
  if [ -n "$SWMASK" ] && [ "${SLOWSTART_SWITCH_HOLD30:-off}" = on ]; then   # test option: after an early switch, sample the lock 30 s (6 windows) on the switched antenna, mask untouched
    echo "HOLD30 t=$(date +%s)"; H=; for k in 1 2 3 4 5 6; do a=$(sample); sleep "$WIN"; b=$(sample); H="$H${H:+,}$(echo "$a $b" | awk '{df=$7-$1; dl=$8-$2; if(df>0) printf "%.0f", 100*dl/df; else print "-"}')"; done
    INJ="$INJ hold30_sw=$H"; fi
  if [ -n "$SLOWSTART_FORCE_SLOW" ] && [ $attempt -le "$SLOWSTART_FORCE_SLOW" ]; then INJ="inj=1(real=$VERDICT)"; VERDICT=SLOW; fi   # TEST ONLY: pretend the first N attempts were slow
  if [ "$VERDICT" = SLOW ] && [ "${SLOWSTART_ANTSWEEP:-${CONF_ANTSWEEP:-on}}" != off ]; then antsweep; INJ="$INJ $ANTSW"; fi   # before any redo; the sweep result rides on the SLOW log line
  case $VERDICT in
   SLOW)
     if [ "$MODE" = log ]; then logline "$(fmt $attempt logonly "$INJ")"; break; fi
     if [ $redos -ge $MAXREDO ]; then   # GUARD: at most 3 redos in a row, then carry on with the picture as it is
       logline "$(fmt $attempt GAVEUP "$INJ")"; echo "SLOWSTART: ########## GAVE UP: still slow after $MAXREDO redos, carrying on with the picture as it is ##########"; break; fi
     logline "$(fmt $attempt redo "$INJ")"; redos=$((redos+1))
     # BANDAID: redo the full start-up (same path as a manual restart) because ~1 in 5 start-ups come up slow for an unknown cause; see notes/BANDAID-slowstart.md
     echo "SLOWSTART: slow start detected (lock $LOCKS %), redo $redos of $MAXREDO"; continue;;
   NOSIGNAL) logline "$(fmt $attempt none "unjudged=nosignal $INJ")"; echo "SLOWSTART: no signal, unjudged"; break;;
   *) logline "$(fmt $attempt none "$INJ")"; break;;
  esac
done

# v2.4 picker: started AFTER the late judge / antsweep / redos are finished, so nothing else touches analog.cmd at the same time.
# Runs on the goggles alone (busybox sh + awk), exits by itself when the daemon restarts (pid changes) or on `off`.
PICKER_MODE=${SLOWSTART_PICKER:-${CONF_PICKER:-off}}
PSCRIPT=/data/local/tmp/antpicker_g.sh; PPID_FILE=/data/local/tmp/odji/picker.pid; BB=/sbin/busybox
case $PICKER_MODE in
 on|watch)
  if adb push "$T/antpicker_g.sh" "$PSCRIPT" >/dev/null 2>&1 && adb shell "chmod 755 $PSCRIPT"; then
    adb shell "rm -f $PPID_FILE; setsid nohup $BB sh $PSCRIPT $PICKER_MODE >/dev/null 2>&1 &" >/dev/null 2>&1; sleep 2
    PP=$(adb shell "cat $PPID_FILE 2>/dev/null" | tr -d '\r\n ')
    if [ -n "$PP" ]; then logline "ts=$(date +%Y-%m-%dT%H:%M:%S) run=$RUN picker=$PICKER_MODE pid=$PP started=ok"; else logline "ts=$(date +%Y-%m-%dT%H:%M:%S) run=$RUN picker=$PICKER_MODE started=FAILED (no pid file after 2 s; see /data/local/tmp/picker.log)"; echo "SLOWSTART: WARNING picker did not start"; fi
  else logline "ts=$(date +%Y-%m-%dT%H:%M:%S) run=$RUN picker=$PICKER_MODE started=FAILED (push of antpicker_g.sh failed)"; echo "SLOWSTART: WARNING picker push failed"; fi;;
 off|"") ;;
 *) logline "ts=$(date +%Y-%m-%dT%H:%M:%S) run=$RUN picker=$PICKER_MODE started=FAILED (PICKER must be on|watch|off)"; echo "SLOWSTART: WARNING bad PICKER value '$PICKER_MODE'";;
esac
exit 0
