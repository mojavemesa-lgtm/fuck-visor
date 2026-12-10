#!/sbin/busybox sh
# run_tests.sh -- unit tests for antpicker_g.sh against fake_daemon.sh. Runs ON the goggles, only inside $D (default /data/local/tmp/fake).
# Usage: run_tests.sh [case-prefix ...]   (no args = all). Output: PASS/FAIL lines + summary; picker log copies kept in $D/case-*.log.
D=/data/local/tmp/fake; BB=/sbin/busybox
export D
SC=$D/antpicker_g.sh
PASS=0; FAIL=0; FAILS=
# scan texts. rms raw = rms*100, g raw = g*1000. Healthy values from real scans.
A0G="a0=178656/1314/1144"; A0B="a0=178656/1314/1500"        # ANT0 good / sick (g>1.35)
A1G="a1=150000/1347/1000"; A1B="a1=143000/1133/2932"        # ANT1 good / sick
A2G="a2=183196/1332/1000"; A2B="a2=183196/1332/1200"        # ANT2 good / sick (g>1.07)
A3G="a3=41012/1250/1000";  A3B="a3=20000/1250/1000"         # ANT3 good / sick (rms<250)
ck() { if eval "$2"; then PASS=$((PASS+1)); echo "  PASS $1"; else FAIL=$((FAIL+1)); FAILS="$FAILS|$1"; echo "  FAIL $1   [$2]"; fi; }
killall_() {
  for f in $D/picker.pid $D/daemon.pid; do [ -f $f ] && { p=$(cat $f); kill $p 2>/dev/null; }; done
  sleep 0.7; for f in $D/picker.pid $D/daemon.pid; do rm -f $f; done
}
# setup LOCKS SCAN [amask.init]: clean dir, scenario, start fake daemon
setup() {
  killall_
  rm -f $D/analog.cmd $D/peek.txt $D/amask.log $D/picker.log $D/picker.log.1 $D/scn.* $D/amask.init $D/analog.status
  : > $D/analog.cmd
  ai=${3:-2}; echo $ai > $D/amask.init
  m=$((1 << ai)); echo "1.0 mono=1 amask applied to capture request = 0x0000000$m" > $D/peek.txt
  echo "$1" > $D/scn.lock; echo "$2" > $D/scn.scan
  $BB sh $D/fake_daemon.sh >/dev/null 2>&1 &
  sleep 1
}
# pk MODE "ENV=.. ENV=.." : start picker in background
pk() {
  m=$1; shift
  env LOG=$D/picker.log DPID_FILE=$D/daemon.pid "$@" $BB sh $SC $m >/dev/null 2>&1 &
  sleep 0.5
}
nscan() { grep -c '^scan-ant' $D/analog.cmd; }
nmask() { grep -c '^set-amask' $D/analog.cmd; }
masks() { grep '^set-amask' $D/analog.cmd | sed 's/set-amask //' | tr '\n' ' '; }
lg() { grep -c "$1" $D/picker.log; }
alive() { [ -f $D/picker.pid ] && [ -d /proc/$(cat $D/picker.pid) ]; }
fin() { cp $D/amask.log $D/case-$1.amask 2>/dev/null; cp $D/picker.log $D/case-$1.log 2>/dev/null; cp $D/analog.cmd $D/case-$1.cmd; killall_; }
want() { case "$1" in "") return 0;; esac; for a in $SEL; do case "$1" in $a*) return 0;; esac; done; return 1; }
SEL="$*"; [ -z "$SEL" ] && SEL="01 02 03 04 05 06 07 08 09 10 11 12 13 14"
run() { want "$1" || return 1; echo "== case $1: $2"; return 0; }

run 01 "healthy: silent, no scans, no switch (20 s)" && {
  setup "97 97 97 97" "$A0G $A1G $A2G $A3G"
  pk on; sleep 20
  ck "01 no scan-ant written" '[ $(nscan) -eq 0 ]'
  ck "01 no set-amask" '[ $(nmask) -eq 0 ]'
  ck "01 log has only the start line" '[ $(wc -l < $D/picker.log) -eq 1 ] && [ $(lg " start ") -eq 1 ]'
  ck "01 picker still running" alive
  fin 01
}
run 02 "ANT2 sick -> ANT3" && {
  setup "97 97 5 97" "$A0G $A1B $A2B $A3G"
  pk on; sleep 24
  ck "02 exactly one scan" '[ $(nscan) -eq 1 ]'
  ck "02 one switch to ANT3 (0x08)" '[ "$(masks)" = "0x08 " ]'
  ck "02 verify ok on ANT3" '[ $(lg "verify ok ant=ANT3") -eq 1 ]'
  ck "02 log has trigger+scan+switch lines" '[ $(lg " trigger ") -eq 1 ] && [ $(lg " scan ANT0") -eq 1 ]'
  fin 02
}
run 03 "ANT3 fails verify -> ANT0" && {
  setup "97 97 5 10" "$A0G $A1B $A2B $A3G"
  pk on; sleep 30
  ck "03 masks 0x08 then 0x01" '[ "$(masks)" = "0x08 0x01 " ]'
  ck "03 verify FAIL ANT3" '[ $(lg "verify FAIL ant=ANT3") -eq 1 ]'
  ck "03 verify ok ANT0" '[ $(lg "verify ok ant=ANT0") -eq 1 ]'
  ck "03 one scan only" '[ $(nscan) -eq 1 ]'
  fin 03
}
run 04 "ANT1 rules (a: good in 2 scans -> used; b: good once only -> not used; c: ANT1 sick too -> stay)" && {
  setup "97 97 5 97" "$A0B $A1G $A2B $A3B"     # only ANT1 is healthy; lock back to normal on ANT1
  pk on; sleep 32
  ck "04a first scan no-candidate, second scan switches to ANT1 (0x02)" '[ "$(masks)" = "0x02 " ] && [ $(lg "why=no-candidate") -ge 1 ] && [ $(nscan) -eq 2 ]'
  ck "04a verify ok ANT1" '[ $(lg "verify ok ant=ANT1") -eq 1 ]'
  fin 04a
  setup "97 97 5 97" "$A0B $A1G $A2B $A3B"
  pk on; sleep 10; echo "$A0B $A1B $A2B $A3B" > $D/scn.scan; sleep 18      # ANT1 good in scan 1 only
  ck "04b ANT1 good once then sick: no switch" '[ $(nmask) -eq 0 ] && [ $(nscan) -ge 2 ]'
  fin 04b
  setup "97 97 5 97" "$A0B $A1B $A2B $A3B"
  pk on; sleep 36
  ck "04c all chains sick: stay (no switch), allbad, backoff keeps scans <= 3" '[ $(nmask) -eq 0 ] && [ $(lg "why=allbad") -ge 1 ] && [ $(nscan) -le 3 ] && [ $(nscan) -ge 1 ]'
  fin 04c
}
run 05 "rate limit: dwell gap >= 8 s; 4/min cap then freeze, unfreeze after quiet" && {
  # flapping: lock 0 everywhere (never healthy), scan always marks the CURRENT antenna sick, others good, verify threshold 0 so each switch 'verifies'
  setup "0 0 0 0" "$A0G $A1G $A2G $A3G"
  for n in 0 1 2 3; do
    x0=$A0G; x1=$A1G; x2=$A2G; x3=$A3G
    case $n in 0) x0=$A0B;; 1) x1=$A1B;; 2) x2=$A2B;; 3) x3=$A3B;; esac
    echo "$x0 $x1 $x2 $x3" > $D/scn.scan.$n
  done
  echo "$A0G $A1G $A2G $A3G" > $D/scn.scan
  pk on T_DWELL=8 T_SCANMIN=1 T_BACKOFF=1 T_VSKIP=2 T_VWIN=2 LOCK_VER=0 T_FREEZE=12
  sleep 30
  ck "05a dwell: at least 2 switches" '[ $(nmask) -ge 2 ]'
  ck "05a dwell: gaps between switches >= 8 s" '$BB awk "NR>1 && (\$1-p)<7.9{bad=1} {p=\$1} END{exit bad}" $D/amask.log'
  fin 05a
  setup "0 0 0 0" "$A0G $A1G $A2G $A3G"
  for n in 0 1 2 3; do
    x0=$A0G; x1=$A1G; x2=$A2G; x3=$A3G
    case $n in 0) x0=$A0B;; 1) x1=$A1B;; 2) x2=$A2B;; 3) x3=$A3B;; esac
    echo "$x0 $x1 $x2 $x3" > $D/scn.scan.$n
  done
  pk on T_DWELL=1 T_SCANMIN=1 T_BACKOFF=1 T_VSKIP=2 T_VWIN=2 LOCK_VER=0 T_FREEZE=12
  sleep 70      # each decision takes ~12 s on the slow fake (2 s scan + 4 s verify + grace), so 4 switches need ~50 s
  ck "05b exactly 4 switches inside 60 s (cap), no 5th" '[ $(nmask) -eq 4 ]'
  ck "05b freeze logged" '[ $(lg "ratelimit freeze") -ge 1 ]'
  s1=$(nscan); sleep 6; s2=$(nscan)
  ck "05b frozen: no scans while still failing" '[ $s1 -eq $s2 ]'
  echo "97 97 97 97" > $D/scn.lock; sleep 20
  ck "05b unfrozen after quiet" '[ $(lg "unfrozen") -eq 1 ]'
  ck "05b still only 4 switches (healthy now)" '[ $(nmask) -eq 4 ]'
  fin 05b
}
run 06 "no transmitter: all chains weak, stay, no flapping (40 s)" && {
  W="a0=10000/900/1000 a1=10000/900/1000 a2=10000/900/1000 a3=10000/900/1000"
  setup "0 0 0 0" "$W"; echo -65 > $D/scn.sig
  pk on; sleep 40
  ck "06 no switch" '[ $(nmask) -eq 0 ]'
  ck "06 nosignal logged" '[ $(lg "why=nosignal") -ge 1 ]'
  ck "06 scans backed off: 1..3 in 40 s" '[ $(nscan) -ge 1 ] && [ $(nscan) -le 3 ]'
  ck "06 picker still running" alive
  fin 06
}
run 07 "return home (a: 3 good scans -> ANT2; b: ANT2 only 'between' -> stay away; c: started away -> no home scans)" && {
  setup "97 97 5 97" "$A0G $A1B $A2B $A3G"
  pk on T_HOMEIV=3 T_HOMEDWELL=4
  sleep 17   # away on ANT3 by now
  ck "07a went to ANT3 first" '[ "$(masks)" = "0x08 " ]'
  echo "97 97 97 97" > $D/scn.lock; echo "$A0G $A1B $A2G $A3G" > $D/scn.scan
  sleep 22
  ck "07a returned home (0x08 then 0x04)" '[ "$(masks)" = "0x08 0x04 " ]'
  ck "07a three homechecks logged then return" '[ $(lg "homecheck n=3/3") -eq 1 ] && [ $(lg "verify ok ant=ANT2") -eq 1 ]'
  n1=$(nscan); sleep 8
  ck "07a after returning: no more scans" '[ $(nscan) -eq $n1 ]'
  fin 07a
  setup "97 97 5 97" "$A0G $A1B $A2B $A3G"
  pk on T_HOMEIV=3 T_HOMEDWELL=4
  sleep 17; echo "97 97 97 97" > $D/scn.lock; echo "$A0G $A1B a2=183196/1332/1050 $A3G" > $D/scn.scan   # g 1.05: not sick, not <1.04
  sleep 22
  ck "07b g=1.05 does not count: stays on ANT3" '[ "$(masks)" = "0x08 " ] && [ $(lg "homecheck n=0/3") -ge 3 ]'
  fin 07b
  setup "97 97 97 97" "$A0G $A1G $A2G $A3G" 3
  pk on T_HOMEIV=3 T_HOMEDWELL=4
  sleep 25
  ck "07c started on ANT3: log homecheck=0, no scans, no switch" '[ $(lg "homecheck=0") -ge 1 ] && [ $(nscan) -eq 0 ] && [ $(nmask) -eq 0 ]'
  fin 07c
}
run 08 "log rotation at LOGMAX" && {
  W="a0=10000/900/1000 a1=10000/900/1000 a2=10000/900/1000 a3=10000/900/1000"
  setup "0 0 0 0" "$W"
  pk on LOGMAX=1500 T_SCANMIN=1 T_BACKOFF=1
  sleep 40
  ck "08 picker.log.1 exists" '[ -f $D/picker.log.1 ]'
  ck "08 current log below LOGMAX + one line" '[ $(wc -c < $D/picker.log) -lt 1900 ]'
  ck "08 rotated file is >= LOGMAX" '[ $(wc -c < $D/picker.log.1) -ge 1500 ]'
  ck "08 picker alive" alive
  cp $D/picker.log.1 $D/case-08.log.1; fin 08
}
run 09 "analog.cmd size cap (12000 B): no write above it, logged, no log spam" && {
  setup "97 97 5 97" "$A0G $A1B $A2B $A3G"
  killall_; : > $D/analog.cmd; i=0; while [ $i -lt 1010 ]; do echo "# pad pad" >> $D/analog.cmd; i=$((i+1)); done   # 10100 B
  i=0; while [ $i -lt 200 ]; do echo "# pad pad pad pad pad" >> $D/analog.cmd; i=$((i+1)); done                                      # + 4600 B -> ~14.7 KB
  rm -f $D/peek.txt; echo "1.0 mono=1 amask applied to capture request = 0x00000004" > $D/peek.txt
  $BB sh $D/fake_daemon.sh >/dev/null 2>&1 & sleep 1
  sz0=$(wc -c < $D/analog.cmd)
  pk on; sleep 24
  ck "09 cmd file unchanged ($sz0 B)" '[ $(wc -c < $D/analog.cmd) -eq $sz0 ]'
  ck "09 cmdfull logged" '[ $(lg "cmdfull") -ge 1 ]'
  ck "09 log not spammed (< 12 lines in 24 s)" '[ $(wc -l < $D/picker.log) -lt 12 ]'
  ck "09 picker alive (watch-like)" alive
  fin 09
}
run 10 "exit rules" && {
  setup "97 97 97 97" "$A0G $A1G $A2G $A3G"
  pk on; sleep 3; echo 99999 > $D/picker.pid; sleep 2
  ck "10a pidfile changed -> exits" '! alive && [ $(lg "stop reason=pidfile-changed") -eq 1 ]'
  fin 10a
  setup "97 97 97 97" "$A0G $A1G $A2G $A3G"
  pk on; sleep 3; kill $(cat $D/daemon.pid); sleep 2
  ck "10b daemon gone -> exits" '[ $(lg "stop reason=daemon-changed") -eq 1 ]'
  ck "10b pid file removed" '[ ! -f $D/picker.pid ]'
  fin 10b
  setup "97 97 97 97" "$A0G $A1G $A2G $A3G"
  pk on; sleep 3; kill $(cat $D/daemon.pid); sleep 0.3; $BB sh $D/fake_daemon.sh >/dev/null 2>&1 & sleep 3
  ck "10c daemon restarted (new pid) -> exits" '[ $(lg "stop reason=daemon-changed") -eq 1 ]'
  fin 10c
  setup "97 97 97 97" "$A0G $A1G $A2G $A3G"
  echo 1000 > $D/scn.uptime; pk on; sleep 3; echo 5 > $D/scn.uptime; sleep 3
  ck "10d uptime went backwards -> exits" '[ $(lg "stop reason=uptime-reset") -eq 1 ]'
  fin 10d
  setup "97 97 97 97" "$A0G $A1G $A2G $A3G"
  pk on; sleep 3; env LOG=$D/picker.log $BB sh $SC off; sleep 2
  ck "10e 'off' stops the running picker" '! alive && [ $(lg "stop reason=pidfile-changed") -eq 1 ] && [ $(lg "mode=off") -eq 1 ]'
  fin 10e
  setup "97 97 97 97" "$A0G $A1G $A2G $A3G"
  pk on; sleep 3; kill $(cat $D/picker.pid); sleep 1
  ck "10f SIGTERM -> logs stop, removes pid file" '[ $(lg "stop reason=signal") -eq 1 ] && [ ! -f $D/picker.pid ]'
  fin 10f
  setup "97 97 97 97" "$A0G $A1G $A2G $A3G"
  pk on; sleep 2; pk on; sleep 3
  ck "10g second picker takes over, first exits (one pid left)" '[ $(lg "stop reason=pidfile-changed") -eq 1 ] && alive'
  fin 10g
}
run 11 "watch mode: scans and logs would-switch, never writes set-amask" && {
  setup "97 97 5 97" "$A0G $A1B $A2B $A3G"
  pk watch; sleep 24
  ck "11 would-switch to ANT3 logged" '[ $(lg "decision would-switch to=ANT3") -ge 1 ]'
  ck "11 no set-amask" '[ $(nmask) -eq 0 ]'
  ck "11 scans backed off (<= 2 in 24 s)" '[ $(nscan) -ge 1 ] && [ $(nscan) -le 2 ]'
  fin 11
}
run 12 "frames stall (<5 frames/3 s) triggers a scan; all chains fine -> stay" && {
  setup "97 97 97 97" "$A0G $A1G $A2G $A3G"; echo 0 > $D/scn.rate
  pk on; sleep 14
  ck "12 trigger logged with frames3=0, one scan, decision cur-looks-fine, no switch" '[ $(lg "frames3=0") -ge 1 ] && [ $(nscan) -ge 1 ] && [ $(lg "why=cur-looks-fine") -ge 1 ] && [ $(nmask) -eq 0 ]'
  fin 12
}
run 13 "mode off / bad mode" && {
  rm -f $D/picker.pid $D/picker.log
  env LOG=$D/picker.log $BB sh $SC off; rc=$?
  ck "13 off exits 0 and logs" '[ $rc -eq 0 ] && [ $(lg "mode=off") -eq 1 ]'
  env LOG=$D/picker.log $BB sh $SC bogus 2>/dev/null; rc=$?
  ck "13 bad mode exits 2" '[ $rc -eq 2 ]'
}
run 14 "scan gets no answer (daemon ignores scan-ant): scanfail logged, no switch, no spam" && {
  setup "97 97 5 97" "$A0G $A1B $A2B $A3G"
  echo "a0=1/1/1" > $D/scn.scan      # malformed answer: only 1 chain
  pk on; sleep 26
  ck "14 scanfail logged, no switch" '[ $(lg "scanfail") -ge 1 ] && [ $(nmask) -eq 0 ]'
  ck "14 scans spaced (<= 3 in 26 s)" '[ $(nscan) -le 3 ]'
  fin 14
}
killall_
echo "SUMMARY pass=$PASS fail=$FAIL"
[ $FAIL -eq 0 ] || echo "FAILED: $FAILS"
