#!/sbin/busybox sh
# antpicker_g.sh on|watch|off  -- smart receive-antenna picker for an own Goggles 3 used as an analog FPV receiver.
# Runs ON the goggles alone (busybox sh + awk); the PC only starts it. It reads the daemon counters, and only when the picture
# lock drops it asks the daemon for ONE per-antenna scan (`scan-ant`) and, if the current antenna is sick, switches the receive
# antenna (`set-amask`). While the picture is healthy it does nothing (no scans, no log lines). Receive only; nothing leaves the goggles.
# Rule and thresholds: tools/antpick_replay/rules.py (per-chain own baselines), design notes/antpick-design-1209.md, plan notes/research/v2.4-install-1209.md.
# Modes: on = decide and switch; watch = decide and log "would switch" only (scans still happen); off = stop a running picker and exit.
# Antenna numbers 0..3 = chains ANT0..ANT3; set-amask bit values 0x01 ANT0, 0x02 ANT1, 0x04 ANT2 (home), 0x08 ANT3.
# Files (all under the daemon dir D): analog.status (counters), analog.cmd (commands, append only, capped), peek.txt (daemon answers), picker.pid.
# Test knobs (env, defaults are the production values): D LOG PIDF DPID_FILE LOGMAX CMDMAX POLL and the T_* / CAPN / HOME_NEED values below.

MODE=${1:-off}
VER=v2.4
D=${D:-/data/local/tmp/odji}
LOG=${LOG:-/data/local/tmp/picker.log}
PIDF=${PIDF:-$D/picker.pid}
LOGMAX=${LOGMAX:-262144}            # GUARD: log rotates to LOG.1 at 256 KB so the log cannot fill the goggles' disk (plan 12-09)
CMDMAX=${CMDMAX:-12000}             # GUARD: never append to analog.cmd above 12000 B; the daemon reads it into a 16384-byte buffer and truncating is unsafe (plan 12-09)
POLL=${POLL:-0.5}                   # counter polling interval, seconds
T_GRACE0=${T_GRACE0:-6}             # no trigger for this long after picker start
T_GRACE_SW=${T_GRACE_SW:-3}         # no trigger for this long after a switch
T_SCANMIN=${T_SCANMIN:-8}           # min seconds between scans
T_BACKOFF=${T_BACKOFF:-16}          # min seconds to next scan after a "no signal / all chains bad / current looks fine" scan
T_DWELL=${T_DWELL:-8}               # min seconds between two switches (first try of a decision)
T_FAILMARK=${T_FAILMARK:-20}        # an antenna that failed verify is not tried again for this long
T_VSKIP=${T_VSKIP:-3}               # verify: skip this long after the switch
T_VWIN=${T_VWIN:-3}                 # verify: measure lock over this long
T_CAPWIN=${T_CAPWIN:-60}            # rate cap window
CAPN=${CAPN:-4}                     # GUARD: max 4 switches inside the cap window, then freeze (flapping protection, plan 12-09)
T_FREEZE=${T_FREEZE:-60}            # freeze ends after this long without a trigger
T_HOMEIV=${T_HOMEIV:-30}            # return-home scan interval
HOME_NEED=${HOME_NEED:-3}           # consecutive good-ANT2 scans needed to return home
T_HOMEDWELL=${T_HOMEDWELL:-12}      # min dwell away before returning home
T_P1AGE=${T_P1AGE:-60}              # ANT1 may be used only if good in the previous scan not older than this
LOCK_TRIG=${LOCK_TRIG:-50}          # sliding 3 s lock below this percent triggers a scan
LOCK_VER=${LOCK_VER:-70}            # verify needs at least this lock percent
NOSIG_RMS=${NOSIG_RMS:-150}         # all four chains below this rms = no transmitter. GUARD: 150 set 2026-12-09 from the live tx-off test (4 cycles, 16 chain readings with tx off: rms 78-107, max 107 on ANT0; tx on: ANT0-2 about 1860-1970, ANT3 about 4x lower = ~250-500). 150 = 1.4 x worst noise reading; any value 110..240 behaves the same
HOMEANT=2                           # home antenna ANT2
AWK="/sbin/busybox awk"; [ -x /sbin/busybox ] || AWK=awk   # the goggles have awk only as a busybox applet

cs() {                        # NOW = wall clock in centiseconds (integer); /proc/uptime is not readable from the adb shell, so date is used
  local t n; t=$(date +%s.%N); n=${t#*.}
  case $n in *[!0-9]*) NOW=$(( ${t%.*} * 100 )); return;; esac        # busybox date has no %N: 1 s resolution only
  n=${n%???????}                                                       # n = first 2 digits of the nanoseconds
  NOW=$(( ${t%.*} * 100 + 1$n - 100 ))                                 # leading 1 avoids octal parsing of e.g. 05
}
log() {
  local ts sz
  ts=$(date '+%m-%d %H:%M:%S')
  echo "$ts ver=$VER $* lock3=${LK3:--} sig=${SIG:--} cur=ANT$CUR" >> "$LOG"
  sz=$(wc -c < "$LOG" 2>/dev/null)
  [ "${sz:-0}" -ge "$LOGMAX" ] && mv -f "$LOG" "$LOG.1"
}
rmpid() { local p; read p < "$PIDF" 2>/dev/null; [ "$p" = "$$" ] && rm -f "$PIDF"; }
die() { log "stop reason=$1"; rmpid; exit 0; }
dpid() {
  local p
  if [ -n "$DPID_FILE" ]; then read p < "$DPID_FILE" 2>/dev/null; [ -n "$p" ] && [ -d "/proc/$p" ] && echo "$p"
  else set -- $(pidof s2_sdr_daemon); echo "$1"; fi
}
rdstat() {
  F=; Lk=; SIG=; UP=
  local k v
  while IFS== read k v; do
    case $k in
      demod_radio_frames) F=$v;; demod_radio_locked) Lk=$v;; signal_db) SIG=$v;; uptime_s) UP=$v;;
    esac
  done < "$D/analog.status" 2>/dev/null
}
check_exit() {
  local p dp
  read p < "$PIDF" 2>/dev/null
  [ "$p" = "$$" ] || { log "stop reason=pidfile-changed"; exit 0; }
  dp=$(dpid)
  [ -n "$dp" ] && [ "$dp" = "$DP0" ] || die daemon-changed
}
wcmd() {                      # append one command line to analog.cmd unless the file is too big; returns 1 if refused
  local sz
  sz=$(wc -c < "$D/analog.cmd" 2>/dev/null)
  if [ "${sz:-0}" -gt "$CMDMAX" ]; then
    cs; if [ $((NOW - CMDFULL_T)) -ge 6000 ]; then CMDFULL_T=$NOW; log "cmdfull size=$sz cap=$CMDMAX refused='$1'"; fi
    return 1
  fi
  echo "$1" >> "$D/analog.cmd"
}
amask_last() { tail -n 200 "$D/peek.txt" 2>/dev/null | grep 'amask applied' | tail -1; }
ant_of() { case ${1##*0x} in *1) echo 0;; *2) echo 1;; *4) echo 2;; *8) echo 3;; *) echo "";; esac; }
mask_of() { case $1 in 0) echo 0x01;; 1) echo 0x02;; 2) echo 0x04;; 3) echo 0x08;; esac; }
push() { set -- $H "$F:$Lk"; [ $# -gt 7 ] && shift; H="$*"; }     # keep the last 7 samples = 3 s at 0.5 s polling
lock3() {                     # sets LK3 (percent or -), FD (frames in window), WFULL (window full)
  set -- $H; WFULL=0; LK3=-; FD=0
  [ $# -lt 7 ] && return
  eval last=\${$#}
  FD=$(( ${last%:*} - ${1%:*} )); local ld=$(( ${last#*:} - ${1#*:} ))
  WFULL=1
  if [ "$FD" -gt 0 ]; then LK3=$(( ld * 100 / FD )); else LK3=0; fi
}

# ---- one scan: sets S0..S3 (sick flag), R/C/G per chain, NOSIG, ALLBAD, HOMEGOOD; returns 1 on no answer
do_scan() {
  local l0 i=0 L
  l0=$(tail -n 200 "$D/peek.txt" 2>/dev/null | grep scanant | tail -1)
  if ! wcmd "scan-ant"; then cs; LASTSCAN=$NOW; return 1; fi
  while [ $i -lt 80 ]; do
    L=$(tail -n 200 "$D/peek.txt" 2>/dev/null | grep scanant | tail -1)
    [ -n "$L" ] && [ "$L" != "$l0" ] && break
    sleep 0.05; i=$((i+1)); L=
  done
  cs; LASTSCAN=$NOW
  case $L in *"scanant status=0x00000000"*) ;; *) log "scanfail raw='${L:-none}'"; return 1;; esac
  eval "$(echo "$L" | $AWK -v nr="$NOSIG_RMS" '{
    n=0; allbad=1; nosig=1
    for (i=1;i<=NF;i++) if ($i ~ /^a[0-3]=/) {
      a=substr($i,2,1); split(substr($i,4), p, "/")
      r=p[1]/100; c=p[2]; g=p[3]/1000          # rms (raw is x100), cm, g = I.std/Q.std (raw is x1000)
      # sick flags per chain against its own baseline (tools/antpick_replay/rules.py)
      if (a==2) s=(g>1.07 || c<1300)
      else if (a==3) s=(g>1.10 || c<1150 || r<250)
      else if (a==0) s=(g>1.35 || c<1200 || r<800)
      else s=(g>1.08 || c<1300)
      printf "S%s=%d R%s=%.0f C%s=%d G%s=%.3f ", a, s, a, r, a, c, a, g
      if (!s) allbad=0
      if (r>=nr) nosig=0
      if (a==2) printf "HOMEGOOD=%d ", (g<1.04 && c>1315)       # home-return test: g<1.04 and cm>1315
      n++
    }
    printf "NSEEN=%d ALLBAD=%d NOSIG=%d\n", n, allbad, nosig }')"
  [ "${NSEEN:-0}" -eq 4 ] || { log "scanfail raw='$L'"; return 1; }
  SCANTXT="ANT0=$R0/$C0/$G0/s$S0 ANT1=$R1/$C1/$G1/s$S1 ANT2=$R2/$C2/$G2/s$S2 ANT3=$R3/$C3/$G3/s$S3"
  return 0
}
failed() { eval "[ \${FAILT$1:-0} -gt $NOW ]"; }
sick() { eval "[ \$S$1 -eq 1 ]"; }
swcount() { local t n=0; cs; for t in $SWT; do [ $((NOW - t)) -lt $((T_CAPWIN*100)) ] && n=$((n+1)); done; echo $n; }
sw_prune() { local t keep=; cs; for t in $SWT; do [ $((NOW - t)) -lt $((T_CAPWIN*100)) ] && keep="$keep $t"; done; SWT=$keep; }

# ---- verify: skip T_VSKIP, measure lock over T_VWIN; sets VOK VPCT VF
verify() {
  local i n f0 l0 f1 l1 df dl pct
  n=$(( T_VSKIP * 2 )); i=0; while [ $i -lt $n ]; do sleep $POLL; check_exit; i=$((i+1)); done
  rdstat; f0=$F; l0=$Lk
  n=$(( T_VWIN * 2 )); i=0; while [ $i -lt $n ]; do sleep $POLL; check_exit; i=$((i+1)); done
  rdstat; f1=$F; l1=$Lk
  VOK=0; df=$(( ${f1:-0} - ${f0:-0} )); dl=$(( ${l1:-0} - ${l0:-0} ))
  if [ "$df" -gt 0 ]; then pct=$(( dl * 100 / df )); else pct=0; fi
  VPCT=$pct; VF=$df
  [ "$df" -ge 5 ] && [ "$pct" -ge "$LOCK_VER" ] && VOK=1
  LK3=$pct
}

# ---- switch to antenna $1 (readback checked); returns 1 if refused
do_switch() {
  local to=$1 a0 a1 i=0 got
  a0=$(amask_last)
  wcmd "set-amask $(mask_of $to)" || return 1
  while [ $i -lt 60 ]; do
    a1=$(amask_last)
    [ -n "$a1" ] && [ "$a1" != "$a0" ] && break
    sleep 0.05; i=$((i+1)); a1=
  done
  cs; LASTSW=$NOW; SWT="$SWT $NOW"; sw_prune
  if [ -n "$a1" ]; then got=$(ant_of "$a1"); [ "$got" = "$to" ] || log "readback-mismatch want=$to got=$got"; [ -n "$got" ] && to=$got
  else log "noreadback want=$to (assuming applied)"; fi
  CUR=$to; H=; GRACEUNTIL=$((NOW + T_GRACE_SW*100))
  return 0
}

# ---- try the candidate list "$1" in order, verify each. $2 = reason text
try_list() {
  local list=$1 why=$2 c first=1 n from
  for c in $list; do
    cs
    failed $c && continue
    if [ $first -eq 1 ] && [ $((NOW - LASTSW)) -lt $((T_DWELL*100)) ]; then log "ratelimit dwell cand=ANT$c"; return 1; fi
    n=$(swcount)
    if [ "$n" -ge "$CAPN" ]; then FROZEN=1; log "ratelimit freeze switches=$n/${T_CAPWIN}s (no scans until ${T_FREEZE}s without trigger)"; return 1; fi
    first=0
    if [ "$MODE" = watch ]; then log "decision would-switch to=ANT$c why=$why $SCANTXT"; BACKUNTIL=$((NOW + T_BACKOFF*100)); return 0; fi
    from=$CUR
    do_switch $c || { log "switch-refused to=ANT$c"; return 1; }
    log "switch from=ANT$from to=ANT$CUR why=$why"
    verify
    cs
    if [ "$VOK" -eq 1 ]; then
      log "verify ok ant=ANT$CUR lock=$VPCT% frames=$VF"
      BACKUNTIL=0
      if [ "$CUR" != "$HOMEANT" ] && [ "$HOMEOK" -eq 1 ]; then AWAY=1; HOMECNT=0; fi
      [ "$CUR" = "$HOMEANT" ] && AWAY=0
      return 0
    fi
    eval "FAILT$CUR=$((NOW + T_FAILMARK*100))"
    log "verify FAIL ant=ANT$CUR lock=$VPCT% frames=$VF (marked failed ${T_FAILMARK}s)"
  done
  log "decision allfailed-or-none tried='$list'"
  return 1
}

# ---- candidate order from the latest scan: ANT2 (home) > ANT3 > ANT0, then ANT1 only if good now and in the previous scan
pick_list() {
  local c list=
  cs
  for c in 2 3 0; do
    [ "$c" = "$CUR" ] && continue
    sick $c && continue
    failed $c && continue
    list="$list $c"
  done
  if [ "$CUR" != 1 ] && ! sick 1 && ! failed 1 && [ "$P1G" -eq 1 ] && [ $((NOW - P1T)) -le $((T_P1AGE*100)) ]; then list="$list 1"; fi
  echo $list
}
upd_p1() { cs; if sick 1; then P1G=0; else P1G=1; fi; P1T=$NOW; }   # ANT1 history for the next scan (pick_list reads the OLD value first)

do_trigger() {
  local lst
  cs
  if [ "$FROZEN" -eq 1 ]; then
    [ $((NOW - FROZELOG)) -ge 1000 ] && { FROZELOG=$NOW; log "trigger frozen (rate cap)"; }
    return
  fi
  [ $((NOW - LASTSCAN)) -lt $((T_SCANMIN*100)) ] && return
  [ "$NOW" -lt "$BACKUNTIL" ] && return
  [ $((NOW - LASTSW)) -lt $((T_DWELL*100)) ] && return
  log "trigger window-lock=${LK3}% frames3=$FD"
  do_scan || { BACKUNTIL=$((NOW + T_SCANMIN*100)); return; }
  cs
  log "scan $SCANTXT"
  if [ "$NOSIG" -eq 1 ]; then log "decision stay why=nosignal (all rms<$NOSIG_RMS)"; BACKUNTIL=$((NOW + T_BACKOFF*100)); upd_p1; return; fi
  if [ "$ALLBAD" -eq 1 ]; then log "decision stay why=allbad"; BACKUNTIL=$((NOW + T_BACKOFF*100)); upd_p1; return; fi
  if ! sick $CUR; then log "decision stay why=cur-looks-fine"; BACKUNTIL=$((NOW + T_BACKOFF*100)); upd_p1; return; fi
  lst=$(pick_list)
  upd_p1
  if [ -z "$lst" ]; then log "decision stay why=no-candidate"; return; fi
  try_list "$lst" "cur-sick"
}

do_homecheck() {
  cs
  [ "$FROZEN" -eq 1 ] && return
  [ $((NOW - LASTSCAN)) -lt $((T_HOMEIV*100)) ] && return
  do_scan || return
  cs
  upd_p1
  if [ "$HOMEGOOD" -eq 1 ]; then HOMECNT=$((HOMECNT+1)); else HOMECNT=0; fi
  log "homecheck n=$HOMECNT/$HOME_NEED ANT2=$R2/$C2/$G2"
  if [ "$HOMECNT" -ge "$HOME_NEED" ] && [ $((NOW - LASTSW)) -ge $((T_HOMEDWELL*100)) ]; then
    if [ "$MODE" = watch ]; then log "decision would-return-home"; HOMECNT=0; return; fi
    try_list "$HOMEANT $CUR" "return-home"
    HOMECNT=0
  fi
}

# ================= main =================
case $MODE in
  on|watch) ;;
  off) read p < "$PIDF" 2>/dev/null; rm -f "$PIDF"; echo "$(date '+%m-%d %H:%M:%S') ver=$VER mode=off stop-requested oldpid=${p:-none}" >> "$LOG"; exit 0;;
  *) echo "usage: $0 on|watch|off" >&2; exit 2;;
esac
CUR=2; SIG=; LK3=-; H=; FROZEN=0; FROZELOG=0; SWT=; AWAY=0; HOMECNT=0; P1G=0; P1T=0; LASTSW=-100000; LASTSCAN=-100000; LASTTRIG=0; BACKUNTIL=0; CMDFULL_T=-100000; HOMEOK=1
DP0=$(dpid)
a=$(amask_last); [ -z "$a" ] && a=$(grep -a 'amask applied' "$D/peek.txt" 2>/dev/null | tail -1)
if [ -n "$a" ]; then c=$(ant_of "$a"); [ -n "$c" ] && CUR=$c; fi
[ "$CUR" != "$HOMEANT" ] && HOMEOK=0        # started away by the early switch: ANT2 is slow until restart, no home-check scans
[ -n "$HOMECHECK" ] && HOMEOK=$HOMECHECK
echo $$ > "$PIDF"
trap 'log "stop reason=signal"; rmpid; exit 0' TERM INT HUP
log "start mode=$MODE pid=$$ dpid=${DP0:-none} homecheck=$HOMEOK cmdsize=$(wc -c < "$D/analog.cmd" 2>/dev/null)"
[ -n "$DP0" ] || die no-daemon
cs; GRACEUNTIL=$((NOW + T_GRACE0*100)); UP0=
while :; do
  sleep $POLL
  check_exit
  rdstat
  [ -n "$F" ] && [ -n "$Lk" ] || continue
  if [ -n "$UP" ] && [ -n "$UP0" ] && [ "$UP" -lt "$UP0" ]; then die uptime-reset; fi
  UP0=$UP
  push; lock3; cs
  [ "$FROZEN" -eq 1 ] && [ $((NOW - LASTTRIG)) -ge $((T_FREEZE*100)) ] && { FROZEN=0; log "unfrozen"; }
  TRIG=0
  if [ "$WFULL" -eq 1 ] && [ "$NOW" -ge "$GRACEUNTIL" ]; then
    if [ "$FD" -lt 5 ] || [ "$LK3" -lt "$LOCK_TRIG" ]; then TRIG=1; fi
  fi
  if [ $TRIG -eq 1 ]; then
    LASTTRIG=$NOW
    do_trigger
  elif [ "$AWAY" -eq 1 ] && [ "$HOMEOK" -eq 1 ] && [ "$CUR" != "$HOMEANT" ] && [ "$NOW" -ge "$GRACEUNTIL" ]; then
    do_homecheck
  fi
done
