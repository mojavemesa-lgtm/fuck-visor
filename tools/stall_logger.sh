#!/bin/bash
# stall_logger.sh [OUTDIR] - logger for the "2 fps" slow state (v1 2026-12-08, v2 2026-12-08 03:40, see notes/stall_log/LOGGER_V2.md).
# Every 2 s ONE adb shell reads everything; one rate.log line: time seq/s ant, radio frames/locked, coast/coasted, signal_db,
# goggles temp_c, daemon uptime + s since bring-up, hdr_wait/period (us), daemon RSS kB / CPU %, thread states, last-30-ticks ring.
# On a stall (<10 seq in 2 s, twice): snapshot incl. the 60 s run-up, then RECOVERY LADDER (a settings, b set-mode, c daemon-only: skipped,
# d full swap), each step logged with "rate back within 8 s?", and one row in stalls.csv.
# Not readable on this goggles (checked 12-08): dmesg, /proc/interrupts, loadavg, meminfo, uptime, /proc/stat, thermal/hwmon; adb shell is uid 0 but su is absent.
O=${1:-./stall_log}; mkdir -p $O; L=$O/rate.log; C=$O/stalls.csv; D=/data/local/tmp/odji
# OWN UNIT (2026-12-08 22:xx, "logger death"): at 10:36:54 the chat session that started us ended and systemd
# SIGKILLed its whole cgroup (the session service), which `setsid nohup` does NOT escape: the logger AND the swap it was running
# (bring-up python after "brload OK") died -> no daemon for 11.5 h. So: re-launch ourselves in our own transient user unit, outside any chat.
# The documented start command (setsid nohup ./stall_logger.sh) still works; `pkill -f '[s]tall_logger'` still stops it.
if [ -z "$STALL_LOGGER_UNIT" ] && [ -z "$NOUNIT" ]; then
  u=stall-logger-$(date +%H%M%S)
  if systemd-run --user --unit=$u --collect -p KillMode=control-group -E STALL_LOGGER_UNIT=$u -E PATH="$PATH" -E HOME="$HOME" \
       ${FIXV:+-E FIXV=$FIXV} ${AMASK:+-E AMASK=$AMASK} ${NOFIX:+-E NOFIX=$NOFIX} ${SLOWFIX:+-E SLOWFIX=$SLOWFIX} ${HEALTHY_AT:+-E HEALTHY_AT=$HEALTHY_AT} ${DMARESET:+-E DMARESET=$DMARESET} ${LADDER_AB:+-E LADDER_AB=$LADDER_AB} ${SWAPFAST+-E SWAPFAST=$SWAPFAST} ${BRINGUP_TRIM+-E BRINGUP_TRIM=$BRINGUP_TRIM} ${HOOK_VARIANT+-E HOOK_VARIANT=$HOOK_VARIANT} ${ODJI_L1C2:+-E ODJI_L1C2=$ODJI_L1C2} \
       /bin/bash "$(readlink -f "$0")" "$O" >/dev/null 2>&1; then
    echo "$(date +%T) logger re-launched in its own user unit $u (FIXV=${FIXV:-fix16})" >> $L; exit 0; fi
  echo "$(date +%T) WARNING: systemd-run failed; logger runs in the caller's cgroup (dies with that chat)" >> $L
fi
echo "$(date +%T) logger start pid=$$ unit=${STALL_LOGGER_UNIT:-none} FIXV=${FIXV:-fix16} LADDER_AB=${LADDER_AB:-0} HOOK_VARIANT=${HOOK_VARIANT-unset(default settlegap)}" >> $L
[ -f $C ] || echo "onset,daemon_uptime_s,s_since_bringup,ant,temp_c,rss_kb,cpu_pct,hdr_wait_us,recovered_by,snapshot" > $C
# one adb call per tick; sets S ANT UP TEMP FR LK COAST COASTED SIG HDR PER RSS TICKS THR; returns 1 if adb gone
tick(){
  local o; o=$(adb shell "head -c 29 $D/sdr-canvas.bin | od -An -tu1 -v | tr '\n' ' '; echo; echo @s; grep -E 'demod_radio_(frames|locked)|coast|signal_db|uptime_s|temp_c' $D/analog.status; echo @t; cat $D/timing.txt; P=\$(pidof s2_sdr_daemon); echo DPID=\$P; echo @p; cut -d' ' -f14,15 /proc/\$P/stat; grep VmRSS /proc/\$P/status; for t in /proc/\$P/task/*; do cut -d' ' -f3 \$t/stat; done | tr -d '\n'; echo" 2>/dev/null) || return 1
  [ -z "$o" ] && return 1
  S=$(echo "$o" | head -1 | awk '{print $13+256*$14+65536*$15+16777216*$16}'); ANT=$(echo "$o" | head -1 | awk '{print $29}')
  [ -z "$S" ] && return 1
  g(){ echo "$o" | grep -m1 -o "$1=[-0-9]*" | cut -d= -f2; }
  UP=$(g uptime_s); TEMP=$(g temp_c); FR=$(g demod_radio_frames); LK=$(g demod_radio_locked); SIG=$(g signal_db); HDR=$(g hdr_wait); PER=$(g period)
  COAST=$(echo "$o" | grep -m1 -o '^coast=[0-9]*' | cut -d= -f2); COASTED=$(g coasted)
  DPID=$(echo "$o" | grep -m1 -o '^DPID=[0-9]*' | cut -d= -f2)
  RSS=$(echo "$o" | grep -m1 VmRSS | tr -dc '0-9'); TICKS=$(echo "$o" | sed -n '/^@p/{n;p}' | awk '{print $1+$2}'); THR=$(echo "$o" | tail -1 | tr -d ' ')
  return 0
}
# wait up to $1 s for rate to return; sets D2 (last 2 s delta). returns 0 if any 2 s delta >= 10
back(){ local t=0 p; tick; p=$S; while [ $t -lt $1 ]; do sleep 2; t=$((t+2)); tick || continue; D2=$((S-p)); p=$S; [ $D2 -ge 10 ] && return 0; done; return 1; }
# send lines to analog.cmd (daemon appends-only, reads first 16 KB; swap_daemon rotates it so it is small)
send(){ for c in "$@"; do adb shell "echo '$c' >> $D/analog.cmd"; sleep 1; done; }
# full swap = recovery ladder step d (shared by the stall ladder and SLOWSTART): fresh daemon bring-up, same FIXV and (inherited) AMASK as the running one
# 2026-12-08 22:xx: a swap is only "done" when a daemon runs AND frames flow (back 8); else retry. Never returns without a daemon.
# GUARD: SWAPTRIES=2 quick tries, then SWAPWAIT=60 s pause between further tries (forever; logs "SWAP GUARD" each time it fires).
# timeout -k: GNU timeout signals its whole process group, so a hung bring-up python dies with swap_daemon.sh.
SWAPTRIES=${SWAPTRIES:-2}; SWAPWAIT=${SWAPWAIT:-60}
fullswap(){
  local n=0
  while true; do
    n=$((n+1))
    timeout -k 10 180 "$(dirname "$(readlink -f "$0")")/swap_daemon.sh" --std ${FIXV:-fix16} >> $O/swap.log 2>&1; rc=$?
    tick; if [ -n "$DPID" ] && back 8; then echo "$(date +%T) swap done rc=$rc try $n: daemon $DPID, frames flowing (d2s=$D2)" >> $L; break; fi
    echo "$(date +%T) swap FAILED rc=$rc try $n (daemon='${DPID}' d2s=${D2:-?})" >> $L
    if [ $n -ge $SWAPTRIES ]; then echo "$(date +%T) SWAP GUARD: $n tries failed, waiting ${SWAPWAIT}s before try $((n+1))" >> $L; sleep $SWAPWAIT; fi
  done
  tick; bring=$(( $(date +%s) - ${UP:-0} )); healthydone=0; slowjoin=   # we saw this bring-up: never "joined late"
}
# BANDAID (2026-12-08): "restart if slow start". About 9 of 21 fresh bring-ups come up "bad" (~4 picture windows/s instead of ~8) and stay bad
# all run; redoing the bring-up rolls again. Root cause (radio FM output of the strong 0x2b windows is noise in a bad start) is OPEN: notes/bimodal-1208.md.
# Measure: demod_radio_locked delta/s (already read in tick) over sinceBU SLOWFROM..SLOWTO s (5..15). Evidence: locked/s tracks pic/s (class 2 of wt.csv):
# good runs 10.0-10.4 locked/s = 7.2-7.9 pic/s, bad 5.2-5.5 = 4.0-4.2 (ratio ~1.3), so pic/s<6 <=> locked/s<SLOWMIN=8 (clean gap). seq/s does not track it (22 win/s in both).
# Remove when the bimodal start is fixed properly. SLOWFIX=0 disables.
SLOWFROM=${SLOWFROM:-5}; SLOWTO=${SLOWTO:-15}; SLOWMIN=${SLOWMIN:-8}; SLOWMAX=3   # GUARD: SLOWMAX=3 slow-start retries in a row, then give up
slowtry=0; slowdone=0; slowlk0=; slowsb0=; slowjoin=1
slowstart_check(){   # $1=sinceBU s; uses LK; sets slowact=1 when a retry swap is due
  slowact=0; [ "${SLOWFIX:-1}" = 0 ] && return; [ $slowdone -eq 1 ] && return; [ -z "$LK" ] && return
  # 2026-12-08 22:10: logger started after the SLOWFROM..SLOWTO window (e.g. on an already-stalled daemon) -> skip the check; it read
  # a stall as "slow start" and swapped before the stall snapshot/head read (lost one stall sample at 22:10:00).
  if [ -n "$slowjoin" ] && [ -z "$slowlk0" ] && [ $1 -ge $SLOWTO ]; then slowjoin=; slowdone=1; echo "$(date +%T) SLOWSTART skipped: logger joined at sinceBU $1 (window $SLOWFROM-$SLOWTO missed)" >> $L; return; fi
  if [ -z "$slowlk0" ]; then [ $1 -ge $SLOWFROM ] && { slowlk0=$LK; slowsb0=$1; }; return; fi
  slowjoin=   # only the logger's first bring-up can be "joined late"
  # 2026-12-08 22:11: measure at least SLOWSPAN=8 s; the verified swap (fullswap waits for frames) can push the first tick to sinceBU ~18,
  # which left a 3 s window (22:11:28 "over sinceBU 18-21").
  [ $1 -lt $SLOWTO ] && return; [ $(( $1 - slowsb0 )) -lt ${SLOWSPAN:-8} ] && return
  slowdone=1; local dt=$(( $1 - slowsb0 )); [ $dt -lt 1 ] && dt=1
  local r10=$(( (LK - slowlk0) * 10 / dt ))   # locked/s x10
  if [ $r10 -ge $((SLOWMIN*10)) ]; then slowtry=0; echo "$(date +%T) SLOWSTART ok: locked/s=$((r10/10)).$((r10%10)) over sinceBU $slowsb0-$1" >> $L; return; fi
  if [ $slowtry -ge $SLOWMAX ]; then echo "$(date +%T) SLOWSTART GUARD: gave up after $SLOWMAX (locked/s=$((r10/10)).$((r10%10)))" >> $L; return; fi
  slowtry=$((slowtry+1)); slowact=1; slowr10=$r10
}
# HEAD READ (2026-12-08, TRIED.md retest 2; (private research note):50-70): reads ONLY (r32 via analog.cmd -> peek.txt, existing
# fix28 path) of the capture/DMA head 0x5002001c..0x50020004, highest first (0x50020000 FAULTS: never read it), plus dump-wintime (slotw =
# DUMP_CTL read-back) and the full analog.status. $1=tag (healthy|stalled) $2=file to append to. Missing/FAILED reads are logged by address.
# patch 03 (2026-12-08, (private research note) section 5): + the whole RX-dump DMA block 0x5002005c..0x50020020
# (high to low; 0x50020000 itself FAULTS, never add it) + DUMP_CTL 0x71203654..0x71203634 (+0x10 bits 23:16 = done sub-frames).
HEADADDRS="0x5002001c 0x50020018 0x50020014 0x50020010 0x5002000c 0x50020008 0x50020004 0x5002005c 0x50020058 0x50020054 0x50020050 0x5002004c 0x50020048 0x50020044 0x50020040 0x5002003c 0x50020038 0x50020034 0x50020030 0x5002002c 0x50020028 0x50020024 0x50020020 0x71203654 0x71203650 0x7120364c 0x71203648 0x71203644 0x71203640 0x7120363c 0x71203638 0x71203634"
# clock/reset block (2026-12-08, (private research note)): 0x4000504c..0x400050b4 (OpenDJI: stock dump-engine clock/reset code
# writes 0x40060 there when cfg bit 8 = 0). READ ONLY; each word passed a one-at-a-time safety read (tools/safety_read.sh) first.
CLKADDRS="0x4000504c 0x40005050 0x40005054 0x40005058 0x4000505c 0x40005060 0x40005064 0x40005068 0x4000506c 0x40005070 0x40005074 0x40005078 0x4000507c 0x40005080 0x40005084 0x40005088 0x4000508c 0x40005090 0x40005094 0x40005098 0x4000509c 0x400050a0 0x400050a4 0x400050a8 0x400050ac 0x400050b0 0x400050b4"
HEADADDRS="$HEADADDRS $CLKADDRS"
NHEAD=$(echo $HEADADDRS | wc -w)
headread(){
  local o rc miss a
  # GUARD: HEADREAD_S=5 s max (patch 03: was 3; 32 reads, +27 clock words 2026-12-08 = 59; a 32-word run takes ~8 ms) for the whole read (brief: must not hold the stall restart longer); logs "HEADREAD GUARD" when it fires, 2026-12-08
  o=$(timeout 5 adb shell "n0=\$(wc -l < $D/peek.txt 2>/dev/null); n0=\${n0:-0}; for a in $HEADADDRS; do echo \"r32 \$a 1\" >> $D/analog.cmd; done; echo dump-wintime >> $D/analog.cmd; i=0; while [ \$i -lt 40 ]; do n=\$(tail -n +\$((n0+1)) $D/peek.txt | grep -c -E 'r32 (0x|FAILED)'); [ \$n -ge $NHEAD ] && break; sleep 0.1; i=\$((i+1)); done; echo ==peek-new; tail -n +\$((n0+1)) $D/peek.txt; echo ==status; cat $D/analog.status; echo ==wintime-tail; head -1 $D/wintime.csv; tail -300 $D/wintime.csv" 2>&1); rc=$?
  { echo "== HEAD READ $1 $(date '+%F %T') rc=$rc"; echo "$o"; } >> $2
  [ $rc -eq 124 ] && echo "$(date +%T) HEADREAD GUARD: $1 read hit the 5 s limit (partial, see $(basename $2))" >> $L
  [ $rc -ne 0 ] && [ $rc -ne 124 ] && echo "$(date +%T) HEADREAD $1 adb failed rc=$rc" >> $L
  miss=; for a in $HEADADDRS; do echo "$o" | grep -q -i "r32 $a 0x" || miss="$miss $a"; done
  local fl; fl=$(echo "$o" | grep -o 'r32 FAILED addr=0x[0-9a-fA-F]* status=0x[0-9a-fA-F]*' | tr '\n' ';')
  if [ -n "$miss" ]; then echo "$(date +%T) HEADREAD $1 MISSING:$miss ${fl:+FAILED: $fl} -> $(basename $2)" >> $L
  else echo "$(date +%T) HEADREAD $1 ok $NHEAD/$NHEAD -> $(basename $2)" >> $L; fi
  echo "$1,$(date +%T),$(echo "$o" | grep -o -i 'r32 0x5002[0-9a-f]* 0x[0-9a-f]*\|r32 0x7120[0-9a-f]* 0x[0-9a-f]*\|r32 0x4000[0-9a-f]* 0x[0-9a-f]*' | awk '{printf "%s=%s ",$2,$3}')" >> $O/head.csv
}
# DMA RESET (opt-in, DMARESET=1; OFF by default; 2026-12-08, (private research note)). Tries to un-stick the RX-dump DMA on a
# confirmed stall WITHOUT a bring-up by toggling 0x50020008 (dump-engine head word, value 1 healthy AND stalled, never written by our
# hook or daemon; OpenDJI calls it "Ch0", meaning guessed). Needs FIXV=fix30d (fix30 + w32 allowed on exactly that word); fix30 answers
# REFUSED and the step logs it and goes on. Rung 1 = rewrite the same value 1 (no-op if plain enable); rung 2 = 0 then 1 back-to-back
# (one peek run). Each rung: reads DMAADDRS before and after (0x50020000 itself FAULTS: never add it), ~1 s wait, then "frames rising?".
# Returns 0 if frames flow again. 0x50020038 is NOT toggled here: the hook already does 1->0 on every capture arm (hook_m7pick.c:553-555).
DMAADDRS="0x5002005c 0x50020038 0x50020018 0x50020008 0x71203644 0x71203634"
dmareset(){   # $1 = stall file
  local rung w nexp o rc fr0 st
  for rung in 1 2; do
    if [ $rung = 1 ]; then w="w32 0x50020008 0x1"; else w="w32 0x50020008 0x0
w32 0x50020008 0x1"; fi
    nexp=$(( 2 * $(echo $DMAADDRS | wc -w) + $(echo "$w" | wc -l) ))
    tick; fr0=$FR; echo "$(date +%T) LADDER e$rung: DMARESET $(echo "$w" | tr '\n' ';') frames=$fr0" >> $L
    # GUARD: DMARESET_S=8 s max per rung (w32 = 3 USB calls, 3 s hook timeout each worst case); logs "DMARESET GUARD" when it fires, 2026-12-08
    o=$(timeout 8 adb shell "n0=\$(wc -l < $D/peek.txt 2>/dev/null); n0=\${n0:-0}; { for a in $DMAADDRS; do echo \"r32 \$a 1\"; done; echo '$w'; for a in $DMAADDRS; do echo \"r32 \$a 1\"; done; } >> $D/analog.cmd; i=0; while [ \$i -lt 60 ]; do n=\$(tail -n +\$((n0+1)) $D/peek.txt | grep -c -E 'r32 (0x|FAILED)|w32 |REFUSED'); [ \$n -ge $nexp ] && break; sleep 0.1; i=\$((i+1)); done; tail -n +\$((n0+1)) $D/peek.txt" 2>&1); rc=$?
    { echo "== DMARESET e$rung $(date '+%F %T') rc=$rc (expect $nexp peek lines: reads before, writes, reads after)"; echo "$o"; } >> $1
    [ $rc -eq 124 ] && echo "$(date +%T) DMARESET GUARD: e$rung hit the 8 s limit (partial, see $(basename $1))" >> $L
    if echo "$o" | grep -q "REFUSED 'w32"; then echo "$(date +%T) LADDER e$rung REFUSED by the daemon (needs FIXV=fix30d) -> skip" >> $L; return 1; fi
    echo "$o" | grep -E 'w32 |FAILED|ABORTED' | sed "s/^/$(date +%T) LADDER e$rung   /" >> $L
    sleep 1; tick; st=$((FR-fr0))
    if [ $st -gt 0 ] && back 4; then echo "$(date +%T) LADDER e$rung WORKED (frames +$st, d2s=$D2)" >> $L; return 0; fi
    echo "$(date +%T) LADDER e$rung no (frames +$st, d2s=${D2:-?})" >> $L
  done
  return 1
}
HEALTHY_AT=${HEALTHY_AT:-30}; healthydone=0   # one healthy reference read per bring-up, at sinceBU >= HEALTHY_AT while flowing
tick; prev=$S; low=0; snapped=0; ptk=$TICKS; pt=$(date +%s); bring=$(( $(date +%s) - ${UP:-0} )); ring=(); lowt=
while true; do
  sleep 2
  tick || { echo "$(date +%T) adb-gone" >> $L; continue; }
  now=$(date +%s); d=$((S-prev)); prev=$S
  cpu=$(( (TICKS-ptk) / (now-pt>0?now-pt:2) )); ptk=$TICKS; pt=$now   # ticks are 1/100 s -> % of one core
  line="$(date +%T) seq=$S d2s=$d ant=$ANT frames=$FR locked=$LK coast=$COAST coasted=$COASTED sig=$SIG temp=$TEMP up=$UP sinceBU=$((now-bring)) hdr_wait=$HDR period=$PER rss=${RSS}k cpu=${cpu}% thr=$THR"
  echo "$line" >> $L; ring+=("$line"); [ ${#ring[@]} -gt 30 ] && ring=("${ring[@]:1}")
  # NO DAEMON (2026-12-08 22:xx): adb answers but no s2_sdr_daemon process for 2 ticks -> straight to a (retried) full swap; the ladder's
  # settings/set-mode steps cannot help a dead daemon. This is what was missing at 10:36 (11.5 h with no daemon). Part of the BANDAID below.
  if [ -z "$DPID" ]; then nod=$((${nod:-0}+1)); else nod=0; fi
  if [ ${nod:-0} -ge 2 ] && [ -z "$NOFIX" ]; then
    echo "$(date +%T) NODAEMON: no s2_sdr_daemon for $nod ticks -> full swap" >> $L; echo "$(date +%T),$UP,$((now-bring)),$ANT,$TEMP,,,,nodaemon_fullswap,-" >> $C
    fullswap; nod=0; prev=$S; low=0; snapped=0; ring=(); ptk=$TICKS; pt=$(date +%s); slowdone=0; slowlk0=; continue
  fi
  if [ $d -lt 10 ]; then low=$((low+1)); [ $low -eq 1 ] && { lowt=$(date +%T); lowe=$now; }; else low=0; snapped=0; fi
  [ $healthydone -eq 0 ] && [ $d -ge 10 ] && [ $((now-bring)) -ge $HEALTHY_AT ] && { headread healthy $O/head_healthy_$(date +%H%M%S).txt; healthydone=1; prev=$S; tick; prev=$S; }
  slowstart_check $((now-bring))
  if [ $slowact -eq 1 ]; then
    echo "$(date +%T) SLOWSTART locked/s=$((slowr10/10)).$((slowr10%10)) < $SLOWMIN at sinceBU $((now-bring)) -> full swap (try $slowtry of $SLOWMAX)" >> $L
    echo "$(date +%T),$UP,$((now-bring)),$ANT,$TEMP,$RSS,$cpu,$HDR,slowstart_fullswap,-" >> $C
    fullswap; prev=$S; low=0; snapped=0; ring=(); ptk=$TICKS; pt=$(date +%s); slowdone=0; slowlk0=; continue
  fi
  if [ $low -ge 2 ] && [ $snapped -eq 0 ]; then
    f=$O/stall_$(date +%H%M%S).txt; echo "STALL $(date) first-low-tick=$lowt up=$UP sinceBU=$((now-bring)) ant=$ANT" > $f
    echo "== RUN-UP (last ${#ring[@]} ticks, ~60 s)" >> $f; printf '%s\n' "${ring[@]}" >> $f
    headread stalled $f   # first, before the other snapshot reads and BEFORE the ladder/auto-swap
    adb shell "echo ==net1; grep -E 'rndis|usb|eth|wlan' /proc/net/dev; echo ==devfreq; cat /sys/class/devfreq/*/cur_freq; echo ==ls-odji-mtimes; ls -l $D | grep -v '\.bin\|analog.cmd\.'; echo ==threads; P=\$(pidof s2_sdr_daemon); for t in /proc/\$P/task/*; do echo \$(cut -d' ' -f1-3,14,15 \$t/stat) wchan=\$(cat \$t/wchan); done; echo ==status; cat $D/analog.status; echo ==timing; cat $D/timing.txt; echo ==log; tail -30 $D/sdr-daemon.log; echo ==gate; tail -5 $D/gatecycle.txt; echo ==cmd; tail -12 $D/analog.cmd; echo ==ps; ps -A -o PID,STAT,TIME,NAME | grep -i -E 'sdr|odji'; sleep 2; echo ==net2; grep -E 'rndis|usb|eth|wlan' /proc/net/dev; echo ==dmesg; dmesg 2>&1 | tail -40" >> $f 2>&1
    echo "$(date +%T) STALL snapshot $f" >> $L; snapped=1
    row="$lowt,$UP,$((now-bring)),$ANT,$TEMP,$RSS,$cpu,$HDR"; how=none
    # BANDAID (2026-12-08): auto recovery on a stall; root cause (radio stops delivering windows, onset abrupt) is open,
    # see notes/radio-gate.md "slow state" + notes/stall_log/. Remove when the stall cause is fixed. Set NOFIX=1 to only log.
    # Ladder: cheap steps first so we learn WHICH one clears it (a daemon-only restart is not possible: STATUS.md:17 ping fails -> step c skipped).
    if [ -z "$NOFIX" ]; then
      A=$ANT; [ "$A" = 0 ] && A=1
      # DMARESET=1: rungs e1/e2 FIRST (on the untouched stall), then straight to d; a/b are skipped (36/36 "no", TRIED.md section 1).
      if [ -n "$DMARESET" ] && [ "$DMARESET" != 0 ]; then
        if dmareset $f; then how=e_dmareset; else echo "$(date +%T) LADDER d: BANDAID auto-swap (after DMARESET)" >> $L; fullswap; how=d_fullswap; fi
      elif [ "${LADDER_AB:-0}" = 0 ]; then
        # 2026-12-08 fix30 ((private research note)): a/b skipped by default. They never cured a real stall (the 2 logged "a WORKED"
        # were a 1-tick blip that re-stalled 5 s later, 03:33, and a fresh daemon still starting, 07:00) and cost ~28 s each time (74-76 s loss).
        # LADDER_AB=1 puts them back. Slow starts never used a/b (straight fullswap), unchanged.
        echo "$(date +%T) LADDER a/b SKIPPED (LADDER_AB=0) -> LADDER d: BANDAID auto-swap" >> $L
        fullswap; how=d_fullswap
      else
      echo "$(date +%T) LADDER a: re-send settings" >> $L
      send "set-demod radio" "set-presend 1" "set-sleep 0" "set-window 30" "set-workers 2" "set-gate 0" "set-antenna $A"
      case "$FIXV" in fix2[5-9]*|fix3[0-9]*) send "set-amask ${AMASK:-0x04}";; esac  # fix25+: keep the antenna mask (standard: ANT2 fixed)
      if back 8; then how=a_settings; echo "$(date +%T) LADDER a WORKED (d2s=$D2)" >> $L; else echo "$(date +%T) LADDER a no (d2s=$D2)" >> $L
        echo "$(date +%T) LADDER b: re-send set-mode" >> $L
        send "set-mode analog band D ch 7 freq 5584"
        if back 8; then how=b_setmode; echo "$(date +%T) LADDER b WORKED (d2s=$D2)" >> $L; else echo "$(date +%T) LADDER b no (d2s=$D2)" >> $L
          echo "$(date +%T) LADDER c: daemon-only restart SKIPPED (no such path in swap_daemon.sh; STATUS.md:17)" >> $L
          echo "$(date +%T) LADDER d: BANDAID auto-swap" >> $L
          fullswap; how=d_fullswap
        fi
      fi
      fi   # DMARESET
      tick; bring=${bring}; [ "$how" = d_fullswap ] && bring=$(( $(date +%s) - ${UP:-0} ))
      echo "$(date +%T) PICLOSS $(( $(date +%s) - ${lowe:-$now} )) s (first low tick $lowt -> recovered by $how)" >> $L
      prev=$S; low=0; snapped=0; ring=(); ptk=$TICKS; pt=$(date +%s); slowdone=0; slowlk0=
    fi
    echo "$row,$how,$(basename $f)" >> $C
  fi
done
