#!/usr/bin/env python3
"""stream_bench MODE SECS PIC_MS - measure the goggles picture stream over one route for SECS seconds.
MODE: adb (adb exec-out, as goggles-stream does today) | serial (sender detached on the goggles with output on /dev/ttyGS0, read from /dev/ttyACM0)
        | idle (nothing started, only goggles CPU counters)
Prints one summary line per run. Receive only. Parsing = same record layout as tools/goggles_stream.py."""
import os, sys, time, struct, select, subprocess, tty, re, statistics
MODE, SECS, PIC_MS = sys.argv[1], float(sys.argv[2]), sys.argv[3]
JPEG_Q = os.environ.get('GOGGLES_JPEG_Q', '90')
TX = '/data/local/tmp/odji_canvas_tx'; SRC = '/data/local/tmp/odji/stream.src'
M_CTX, M_STA, M_CTJ = 0x31585443, 0x31415453, 0x314a5443
SH = 'S=$(cat %s 2>/dev/null); ' % SRC
TXCMD = '%s -p %s -q %s ${S:+-s $S}' % (TX, PIC_MS, JPEG_Q)
TTYSET = 'stty raw -echo -icrnl -ixon -ixoff -iuclc -ixany -imaxbel -iutf8 <&3'  # raw both ways; toybox "raw" alone leaves icrnl/ixon set; must be applied on an fd that stays open (reset on close)

def adb(cmd, **kw): return subprocess.run(['adb', 'shell', cmd], capture_output=True, text=True, timeout=30, **kw)
def snap():
    r = adb('for n in odji_canvas_tx adbd s2_sdr_daemon; do for p in $(pidof $n); do echo "P $n $p $(cat /proc/$p/stat)"; done; done')
    out = {}
    for l in r.stdout.splitlines():
        if l.startswith('P '):
            _, n, p, rest = l.split(' ', 3)
            f = rest.rsplit(')', 1)[1].split()
            out[n] = (int(f[11]), int(f[12]))   # utime, stime in clock ticks (1/100 s): stat fields 14,15
    return out
def sh_out(c): return adb(c).stdout.strip()

assert not sh_out('pidof odji_canvas_tx'), 'a sender is already running on the goggles'
fd = -1; p = None
if MODE == 'serial':
    fd = os.open('/dev/ttyACM0', os.O_RDONLY | os.O_NOCTTY); tty.setraw(fd)
    stale = 0   # bytes left in the gadget/tty buffers by the previous (killed) sender: read and dropped until the line is quiet for 0.5 s, BEFORE the new sender starts
    while select.select([fd], [], [], 0.5)[0]: stale += len(os.read(fd, 262144))
    print('stale bytes dropped before start: %d' % stale)
s0 = snap(); t0 = time.time()
if MODE == 'adb':
    p = subprocess.Popen(['adb', 'exec-out', SH + 'exec ' + TXCMD], stdout=subprocess.PIPE, stderr=subprocess.PIPE, bufsize=0); fd = p.stdout.fileno()
elif MODE == 'serial':
    r = adb("setsid nohup sh -c 'exec 3<>/dev/ttyGS0; %s; %s exec %s >&3' </dev/null >/dev/null 2>/data/local/tmp/odji/tx_serial.err &" % (TTYSET, SH, TXCMD))
    assert r.returncode == 0, r
def find_sync(b):   # first offset where an STA1 record (magic, len<65536) is followed by another valid record magic; -1 = not yet
    i = b.find(b'STA1')
    while i >= 0:
        if len(b) >= i + 8:
            n = struct.unpack_from('<I', b, i + 4)[0]
            if n < 65536 and len(b) >= i + 8 + n + 4 and struct.unpack_from('<I', b, i + 8 + n)[0] in (M_CTX, M_STA, M_CTJ): return i
            if n >= 65536: pass
            elif len(b) < i + 8 + n + 4: return -1
        i = b.find(b'STA1', i + 1)
    return -1
synced = MODE != 'serial'; dropped = 0
buf = bytearray(); pics = 0; picbytes = 0; stas = 0; seqs = []; tpic = []; lat = []; total = 0; first = None
end = t0 + SECS; err = None
while MODE != 'idle' and time.time() < end:
    rem = end - time.time()
    if not select.select([fd], [], [], min(rem, 5))[0]:
        if time.time() < end - 0.05: err = 'no data for 5 s'; break
        continue
    c = os.read(fd, 262144)
    if not c: err = 'eof'; break
    total += len(c); buf += c; now = time.time()
    if first is None: first = now
    if not synced:   # GUARD: serial only, once per start: drop leftover bytes of an earlier sender until the first valid record chain; the count is printed
        k = find_sync(buf)
        if k < 0:
            if len(buf) > 1 << 20: err = 'no sync in 1 MB'; break
            continue
        dropped = k; del buf[:k]; synced = True
    while len(buf) >= 8:
        magic, n = struct.unpack_from('<2I', buf, 0)
        if magic == M_STA:
            if len(buf) < 8 + n: break
            m = re.search(r'ms=(\d+)', buf[8:8 + n].decode('utf8', 'replace'))
            if m: lat.append(int(now * 1000) - int(m.group(1))); stas += 1
            del buf[:8 + n]
        elif magic in (M_CTX, M_CTJ):
            if len(buf) < 84: break
            clen = struct.unpack_from('<I', buf, 80)[0]
            if len(buf) < 84 + clen: break
            pics += 1; picbytes += 84 + clen; seqs.append(struct.unpack_from('<I', buf, 4)[0]); tpic.append(now)
            del buf[:84 + clen]
        else:
            err = 'bad magic 0x%08x after %d pics' % (magic, pics); break
    if err: break
if MODE == 'idle': time.sleep(SECS)
t1 = time.time(); s1 = snap()
# stop sender
if MODE == 'adb': p.kill(); p.wait()
if MODE == 'serial': os.close(fd); sh_out('kill $(pidof odji_canvas_tx)')
time.sleep(1)
left = sh_out('pidof odji_canvas_tx')
el = t1 - t0
def cpu(n, base):
    if n not in s1: return float('nan')
    d = sum(s1[n]) - (sum(base[n]) if n in base else 0)
    return d / 100.0 / el * 100  # percent of one core
gaps = [b - a for a, b in zip(tpic, tpic[1:])]
print('RUN mode=%s p=%s q=%s secs=%.1f err=%s leftover_sender=%r resync_dropped=%d' % (MODE, PIC_MS, JPEG_Q, el, err, left, dropped))
print('  pics=%d (%.2f/s) pic_bytes=%d all_bytes=%d (%.0f KB/s) sta=%d seq_first=%s seq_last=%s dup_or_back=%d max_pic_gap=%.2fs' % (pics, pics / el, picbytes, total, total / el / 1000, stas, seqs[:1], seqs[-1:], sum(1 for a, b in zip(seqs, seqs[1:]) if b <= a), max(gaps) if gaps else 0))
if lat: print('  sta_latency_ms (pc_recv - goggles ms, clock offset incl.) min=%d med=%d p95=%d max=%d' % (min(lat), statistics.median(lat), sorted(lat)[int(len(lat) * .95) - 1], max(lat)))
print('  goggles CPU %% of one core (utime+stime from /proc/PID/stat; /proc/stat is not readable from this shell): sender(since its start)=%.1f adbd=%.1f s2_sdr_daemon=%.1f' % (
    cpu('odji_canvas_tx', {}) if MODE != 'idle' else 0, cpu('adbd', s0), cpu('s2_sdr_daemon', s0)))
