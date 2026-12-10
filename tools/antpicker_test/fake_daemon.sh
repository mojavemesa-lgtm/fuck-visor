#!/sbin/busybox sh
# fake_daemon.sh -- stand-in for the goggles analog daemon, for unit tests of tools/antpicker_g.sh. Touches only $D (default /data/local/tmp/fake).
# Every 0.1 s: advances demod_radio_frames (+rate) and demod_radio_locked (lock % of the current antenna), rewrites analog.status every 0.5 s,
# reads new bytes of analog.cmd (by byte offset like the real daemon): `scan-ant` -> appends a scanant line to peek.txt, `set-amask 0x0N` -> switches
# the current antenna and appends an "amask applied" line. Scenario files (rewrite them while it runs):
#   scn.lock  four integers: lock percent for ANT0..ANT3        scn.rate frames per 0.1 s (default 3 = 30 f/s)
#   scn.scan  the "a0=rms*100/cm/g*1000 a1=.. a2=.. a3=.." part of the scan reply; scn.scan.N is used instead while ANT N is current, if it exists
#   scn.sig   signal_db (default -38)   scn.uptime  override uptime_s    amask.init  starting antenna 0..3 (default 2)
D=${D:-/data/local/tmp/fake}
echo $$ > $D/daemon.pid
CURA=$(cat $D/amask.init 2>/dev/null); CURA=${CURA:-2}
OFF=$(wc -c < $D/analog.cmd)
F=1000; L=900; ACC=0; TK=0
while :; do
  sleep 0.1
  TK=$((TK+1))
  set -- $(cat $D/scn.lock 2>/dev/null); eval pct=\${$((CURA+1)):-97}
  rate=$(cat $D/scn.rate 2>/dev/null); rate=${rate:-3}
  F=$((F+rate)); ACC=$((ACC + pct*rate)); L=$((L + ACC/100)); ACC=$((ACC%100))
  if :; then      # status rewritten every tick (the busy goggles run a tick in ~0.2-0.3 s, so every-5th-tick left verify windows with stale counters)
    up=$(date +%s); [ -f $D/scn.uptime ] && up=$(cat $D/scn.uptime)
    sig=$(cat $D/scn.sig 2>/dev/null); sig=${sig:--38}
    printf 'link=1\nsignal_db=%s\nuptime_s=%s\ndemod_radio_frames=%s\ndemod_radio_locked=%s\ncoast=1 coasted=3 cmd_full=0\n' "$sig" "$up" $F $L > $D/analog.status.tmp
    mv -f $D/analog.status.tmp $D/analog.status
  fi
  SZ=$(wc -c < $D/analog.cmd)
  if [ "$SZ" -gt "$OFF" ]; then
    NEW=$(tail -c +$((OFF+1)) $D/analog.cmd); OFF=$SZ
    while read c a; do
      case $c in
        scan-ant)
          s=$D/scn.scan.$CURA; [ -f $s ] || s=$D/scn.scan
          echo "$(date +%s.%N) mono=1 scanant status=0x00000000 us=14879 n=8192,8192 st=0x731ec001,0x731d8001 $(cat $s)" >> $D/peek.txt ;;
        set-amask)
          case $a in 0x01) CURA=0;; 0x02) CURA=1;; 0x04) CURA=2;; 0x08) CURA=3;; esac
          echo "$(date +%s.%N) $a" >> $D/amask.log
          echo "$(date +%s.%N) mono=1 amask applied to capture request = 0x0000000${a#0x0}" >> $D/peek.txt ;;
      esac
    done <<EOT
$NEW
EOT
  fi
done
