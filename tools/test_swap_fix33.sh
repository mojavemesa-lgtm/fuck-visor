#!/bin/bash
# test_swap_fix33.sh - OFFLINE dry run of `HOOK_VARIANT=ov swap_daemon.sh --std fix33` (same fake-adb idea as a swap-time test; same fake adb/bring-up). No goggles, no real adb.
# A fake `adb` (first on PATH) runs the goggles-side shell commands locally under a fake root (/data/local/tmp -> $F/data/local/tmp),
# a fake bring-up prints the real log lines with ~1 s gaps, a fake daemon writes analog.status 0.5 s after start and logs every
# analog.cmd line it sees with its time. Checks: same command lines in both paths, no line lost to the "skip lines present at start".
# usage: tools/test_swap_fix33.sh
set -e
REPO=$(cd "$(dirname "$0")/.." && pwd)
F=$(mktemp -d "${TMPDIR:-/tmp}/swapfast-test.XXXX"); trap 'pkill -f "$F/data" 2>/dev/null; rm -rf "$F"' EXIT
mkdir -p $F/bin $F/odji/sdr $F/data/local/tmp/odji
cat > $F/bin/adb <<EOF
#!/bin/bash
# fake adb: shell/exec-out run locally with the path mapped; push = logged no-op (never copy an ARM binary into the fake root)
echo "\$(date +%T.%N | cut -c1-12) adb \$*" | cut -c1-200 >> $F/adb.log
case "\$1" in
  shell|exec-out) shift; c="\$*"; c="\${c//\/data\/local\/tmp/$F/data/local/tmp}"; exec bash -c "\$c";;
  push) exit 0;;
  *) exit 0;;
esac
EOF
chmod +x $F/bin/adb
# fake daemon: ready marker after 0.5 s, then reads analog.cmd like fix30 (skips what was there at start; analog.status rename)
cat > $F/data/local/tmp/s2_sdr_daemon.fix33 <<EOF
#!/bin/bash
D=$F/data/local/tmp/odji; start=\$(date +%s.%N); sleep 0.5
pos=\$(stat -c %s \$D/analog.cmd 2>/dev/null || echo 0); echo "skipped-at-start bytes=\$pos" >> $F/daemon.log
echo "uptime_s=0 \$\$" > \$D/analog.status.tmp; mv \$D/analog.status.tmp \$D/analog.status
end=\$(( \$(date +%s) + 25 ))
while [ \$(date +%s) -lt \$end ]; do n=\$(stat -c %s \$D/analog.cmd 2>/dev/null || echo 0)
  if [ \$n -gt \$pos ]; then tail -c +\$((pos+1)) \$D/analog.cmd | head -c \$((n-pos)) | while IFS= read -r l; do
    echo "t+\$(echo "\$(date +%s.%N) - \$start" | awk '{printf "%.2f", \$1-\$3}' ) \$l" >> $F/daemon.log; done; pos=\$n; fi; sleep 0.04; done
EOF
chmod +x $F/data/local/tmp/s2_sdr_daemon.fix33
echo "old history line" > $F/data/local/tmp/odji/analog.cmd
echo "uptime_s=999 old" > $F/data/local/tmp/odji/analog.status
# fake bring-up: the real lines, compressed to ~3 s
cat > $F/odji/sdr/s2_ap_bringup.py <<'EOF'
import time,sys
for l in ["[*] Stopping dji_sdrs_agent and pulsing gpio0 reset...","brload OK","[+] LK console ']' synced",
          "[+] All 12 stock Sparrow2 images staged","[*] Triggering LK stock AP boot","[+] Hooked AP enumerated 2ca3:1020",
          "[*] Starting dji.sdrs_agent_service=1","[+++] POST-SDRS_AGENT USB 3.0 PING OK: PONG tick=6737"]:
    print(l, flush=True); time.sleep(0.4)
sys.exit(int(__import__('os').environ.get('FAKE_BRINGUP_RC','0')))
EOF
run(){ rm -f $F/daemon.log $F/adb.log; pkill -f "$F/data" 2>/dev/null || true
  t=$(date +%s.%N); env "$@" PATH=$F/bin:$PATH ODJI=$F/odji bash $REPO/tools/swap_daemon.sh --std ${FIXN:-fix33} > $F/out.txt 2>&1; rc=$?
  sleep 4; echo "rc=$rc  wall=$(awk -v a=$t -v b=$(date +%s.%N) 'BEGIN{printf "%.1f", b-a-4}') s  adb calls=$(wc -l < $F/adb.log)"
  sed 's/^/    daemon: /' $F/daemon.log; }
set +e; run HOOK_VARIANT=ov AMASK=0x04 SWAPFAST=0; set -e; tail -5 $F/out.txt | cut -c1-200
echo "--- swap_daemon output (relevant lines)"; grep -E "hook blob|antenna mask|pushed|ABORT" $F/out.txt | sed 's/^/    /'
grep -q "hook blob: m7pick-ov" $F/out.txt || { echo "FAIL: ov pair not selected"; exit 1; }
grep -q "hook blob sha f5236d7ac78b (ov) in place" $F/out.txt || { echo "FAIL: ov blob not placed"; exit 1; }
grep -q "antenna mask: 0x04" $F/out.txt || { echo "FAIL: no antenna mask line"; exit 1; }
grep -q "set-mode analog" $F/daemon.log && grep -q "set-amask 0x04" $F/daemon.log || { echo "FAIL: standard command lines missing"; exit 1; }
# fix round 2 (2026-12-09): fix33 + HOOK_VARIANT=ov starts the overlap by itself, in BOTH paths; any other variant does not
grep -q "set-overlap 1" $F/daemon.log || { echo "FAIL: ov + fix33 (SWAPFAST=0) did not send set-overlap 1"; exit 1; }
echo "PASS: SWAPFAST=0 path sent set-overlap 1 (once: $(grep -c 'set-overlap 1' $F/daemon.log))"
[ "$(grep -c 'set-overlap 1' $F/daemon.log)" = 1 ] || { echo "FAIL: set-overlap sent more than once"; exit 1; }
set +e; run HOOK_VARIANT=ov AMASK=0x04 SWAPFAST=1; set -e
grep -q "set-overlap 1" $F/daemon.log || { echo "FAIL: ov + fix33 (SWAPFAST=1 path) did not send set-overlap 1"; exit 1; }
echo "PASS: SWAPFAST=1 path sent set-overlap 1"
set +e; run HOOK_VARIANT=fa AMASK=0x04 SWAPFAST=0; set -e
! grep -q "set-overlap" $F/daemon.log || { echo "FAIL: fa variant must NOT get set-overlap"; exit 1; }
set +e; run HOOK_VARIANT=fa AMASK=0x04 SWAPFAST=1; set -e
! grep -q "set-overlap" $F/daemon.log || { echo "FAIL: fa variant (fast path) must NOT get set-overlap"; exit 1; }
echo "PASS: HOOK_VARIANT=fa + fix33 sends no set-overlap (both paths); ov + fix33 self-starts the overlap"
