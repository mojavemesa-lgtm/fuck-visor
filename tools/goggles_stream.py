#!/usr/bin/env python3
"""goggles_stream - always-on receiver of the goggles' canvas sender (odji_canvas_tx), run by the systemd user service
`goggles-stream`. ONE adb stream carries both record types (see tools/canvas_tx/odji_canvas_tx.c):
  STA1 (status text line, about 1/s) -> appended to logs/stream/status-YYYYMMDD.log with the PC receive time in front
  CTX1 (LZ4 picture) / CTJ1 (JPEG picture, default since 2026-12-10) / CTY1 (raw YUV picture, opt-in GOGGLES_RAW=1) -> the newest record is kept as /dev/shm/goggles_latest.rec (atomic rename);
                                         tools/live_view.py reads that file, so closing/opening the window never touches adb.
Read-only on the goggles. Log line: "<PC time ISO> pc_ms=<PC epoch ms> ms=<goggles epoch ms> seq=.. ant=.. key=val ...".
Events (stream down/up, prune) are lines starting "<PC time> EVENT ...". Finished days are gzipped at the next day's first line."""
import os, sys, time, struct, select, subprocess, glob, gzip, shutil, datetime, tty

TX = '/data/local/tmp/odji_canvas_tx'
SRC = '/data/local/tmp/odji/stream.src'  # optional marker file on the goggles: one line = AnalG3N shared-memory path; present = sender reads it directly (-s, no bridge process); absent = sender reads the canvas file (ours / bridge mode). Written by tools/start_analg3n.sh
PIC_MS = os.environ.get('GOGGLES_PIC_MS', '250')  # min ms between pictures: 250 costs the daemon ~2 pictures/s, 40 (25/s) costs ~10 (measured 2026-12-10)
JPEG_Q = os.environ.get('GOGGLES_JPEG_Q', '90')  # JPEG quality of pictures (0 = old LZ4 CTX1 records). Measured 2026-12-10, daemon pictures/s lost vs stream off: q90 ~1.5 (85 KB/pic), q50 ~0.8 (45 KB/pic), LZ4 ~2.3 (330 KB/pic)
LOGDIR = os.path.expanduser('~/free-visor/logs/stream')
LATEST = '/dev/shm/goggles_latest.rec'
SILENCE_S = 10      # GUARD: no byte for 10 s (status lines come every 1 s) = dead adb pipe: kill it, log it, reconnect (2026-12-10)
KEEP_DAYS = 60      # GUARD: gzipped day files older than 60 days are deleted, each deletion is logged (2026-12-10)
M_CTX, M_STA, M_CTJ, M_CTY = 0x31585443, 0x31415453, 0x314a5443, 0x31595443  # 'CTX1' LZ4 picture, 'STA1' status, 'CTJ1' JPEG picture, 'CTY1' raw YUV picture (same 84-byte head as CTX1)
STATS_S = 10   # an 'EVENT rx-stats' line every 10 s while pictures arrive: pictures, MB, bad records (total since service start)
bad_records = 0

cur_day, cur_f = None, None

def log(text):
    """append one line; rotate by PC date"""
    global cur_day, cur_f
    now = datetime.datetime.now()
    day = now.strftime('%Y%m%d')
    if day != cur_day:
        if cur_f: cur_f.close()
        old = cur_day
        cur_day = day
        cur_f = open(os.path.join(LOGDIR, 'status-%s.log' % day), 'a')
        for p in glob.glob(os.path.join(LOGDIR, 'status-*.log')):  # finished days: gzip
            if not p.endswith('status-%s.log' % day):
                with open(p, 'rb') as a, gzip.open(p + '.gz', 'wb') as b: shutil.copyfileobj(a, b)
                os.remove(p)
                cur_f.write('%s EVENT gzip %s\n' % (now.isoformat(timespec='milliseconds'), os.path.basename(p)))
        for p in glob.glob(os.path.join(LOGDIR, 'status-*.log.gz')):
            if time.time() - os.path.getmtime(p) > KEEP_DAYS * 86400:
                os.remove(p)
                cur_f.write('%s EVENT GUARD-prune deleted %s (older than %d days)\n' % (now.isoformat(timespec='milliseconds'), os.path.basename(p), KEEP_DAYS))
    cur_f.write('%s %s\n' % (now.isoformat(timespec='milliseconds'), text))
    cur_f.flush()

RAW = os.environ.get('GOGGLES_RAW', '1') == '1'    # DEFAULT since 2026-12-10 07:16 (owner kept it; GOGGLES_RAW=0 = back to JPEG 4/s): raw YUV pictures at every decoder commit (sender -y, record CTY1, ~290 KB each); default 0 = JPEG as above. Switch: the private command notes (not published) 'raw stream'
RAW_CHROMA = os.environ.get('GOGGLES_RAW_CHROMA', '42')  # -y value: 42 = chroma 1/4 horizontally x 1/2 vertically (288,000 B/picture), 44 = 1/4 x 1/4 (259,200 B), 41 = 1/4 x full
TXOPTS = ('-p 0 -y %s' % RAW_CHROMA) if RAW else ('-p %s -q %s' % (PIC_MS, JPEG_Q))
TXCMD = 'S=$(cat %s 2>/dev/null); exec %s %s ${S:+-s $S}' % (SRC, TX, TXOPTS)
LINK = os.environ.get('STREAM_LINK', 'serial')  # DEFAULT serial since 2026-12-10 06:00 (owner); 'adb' = sender output over adb exec-out (STREAM_LINK=adb to go back); 'serial' = sender runs detached on the goggles with its output on the spare USB serial port /dev/ttyGS0, read here from the DJI ACM port (measured 2026-12-10: research/usb-channel-1210.md)
if LINK not in ('adb', 'serial'): raise SystemExit('goggles_stream: STREAM_LINK must be adb or serial, got %r' % LINK)
PIDF = '/data/local/tmp/odji/tx_serial.pid'   # pid of the detached serial-route sender (kill by pid, never by name: goggles_snap runs a second odji_canvas_tx)
KILL_SERIAL = 'P=$(cat %s 2>/dev/null); [ -n "$P" ] && [ "$(cat /proc/$P/comm 2>/dev/null)" = odji_canvas_tx ] && kill $P; true' % PIDF
# serial route: the sender itself holds the tty open as fd 3 (the gadget tty drops its settings when closed) and makes it raw both ways (toybox "stty raw" alone leaves icrnl/ixon on)
LAUNCH_SERIAL = KILL_SERIAL + '; sleep 0.3; setsid nohup sh -c "exec 3<>/dev/ttyGS0; stty raw -echo -icrnl -ixon -ixoff -iuclc -ixany -imaxbel -iutf8 <&3 || exit 3; echo \\$\\$ > %s; S=\\$(cat %s 2>/dev/null); exec %s %s \\${S:+-s \\$S} >&3" </dev/null >/dev/null 2>/data/local/tmp/odji/tx_serial.err &' % (PIDF, SRC, TX, TXOPTS)

def adb_sh(cmd):
    r = subprocess.run(['adb', 'shell', cmd], capture_output=True, text=True, timeout=30)   # GUARD: 30 s timeout, a hung adb raises (logged by main) instead of hanging the service
    if r.returncode: raise OSError('adb shell failed rc=%d %s' % (r.returncode, (r.stderr + r.stdout).strip()[:300]))

def find_sync(b):
    """serial route only: first offset where an STA1 record is followed by another valid record magic, -1 = need more bytes.
    GUARD: after a sender was killed the gadget tty still holds bytes of its last records (4-12 KB, arriving in pieces) which would
    be read as a broken record; they are dropped here, once per connection, and the dropped count is logged. Mid-stream bad magic stays an error."""
    i = b.find(b'STA1')
    while i >= 0:
        if len(b) < i + 8: return -1
        n = struct.unpack_from('<I', b, i + 4)[0]
        if n < 65536:
            if len(b) < i + 12 + n: return -1
            if struct.unpack_from('<I', b, i + 8 + n)[0] in (M_CTX, M_STA, M_CTJ, M_CTY): return i
        i = b.find(b'STA1', i + 1)
    return -1

def bad_record(why):
    """count + log a bad picture record, then raise: the stream framing is lost, main() logs stream-down and reconnects (never skipped silently)"""
    global bad_records
    bad_records += 1
    log('EVENT bad-record #%d %s' % (bad_records, why))
    raise ValueError(why)

def stream_once():
    p = None
    if LINK == 'serial':
        ports = glob.glob('/dev/serial/by-id/usb-DJI_Goggles3-*-if00')   # by-id so the Espressif board on ttyACM1 can never be picked
        if len(ports) != 1: raise OSError('expected exactly one DJI Goggles3 serial port, found %r' % ports)
        fd = os.open(ports[0], os.O_RDONLY | os.O_NOCTTY); tty.setraw(fd)   # open + raw BEFORE the sender starts
        try:
            adb_sh(KILL_SERIAL)   # stop an old sender first so no new bytes follow the drain below
            stale = 0
            while select.select([fd], [], [], 0.5)[0]: stale += len(os.read(fd, 262144))   # GUARD: leftovers of the old sender, read and dropped until the line is quiet for 0.5 s
            adb_sh(LAUNCH_SERIAL)
            if stale: log('EVENT serial-start dropped %d stale bytes' % stale)
        except BaseException: os.close(fd); raise
    else:
        p = subprocess.Popen(['adb', 'exec-out', TXCMD], stdout=subprocess.PIPE, stderr=subprocess.PIPE, bufsize=0)
        fd = p.stdout.fileno()
    buf = bytearray()
    got_any = False
    st_pics = st_bytes = 0; st_t0 = time.time()
    synced = p is not None
    try:
        while True:
            if not select.select([fd], [], [], SILENCE_S)[0]:
                log('EVENT GUARD-silence no data for %d s, killing adb and reconnecting' % SILENCE_S)
                return 'silence'
            c = os.read(fd, 262144)
            if not c:
                if p is None: return 'serial port closed (EOF)'
                return 'adb ended rc=%s %s' % (p.poll(), p.stderr.read(300).decode('utf8', 'replace').strip())
            buf += c
            tnow = time.time()
            if tnow >= st_t0 + STATS_S:
                if st_pics: log('EVENT rx-stats %.1fs pictures=%d MB=%.2f pictures_per_s=%.1f MB_per_s=%.2f bad_records=%d' % (tnow - st_t0, st_pics, st_bytes / 1e6, st_pics / (tnow - st_t0), st_bytes / 1e6 / (tnow - st_t0), bad_records))
                st_pics = st_bytes = 0; st_t0 = tnow
            if not synced:
                k = find_sync(buf)
                if k < 0:
                    if len(buf) > 1 << 20: raise ValueError('no record start found in the first 1 MB from the serial port')
                    continue
                if k: log('EVENT serial-resync dropped %d bytes' % k)
                del buf[:k]; synced = True
            while len(buf) >= 8:
                magic, n = struct.unpack_from('<2I', buf, 0)
                if magic == M_STA:
                    if n > 65536: raise ValueError('bad STA1 length %d' % n)
                    if len(buf) < 8 + n: break
                    now_ms = int(time.time() * 1000)
                    log('pc_ms=%d %s' % (now_ms, bytes(buf[8:8 + n]).decode('utf8', 'replace').rstrip('\n')))
                    del buf[:8 + n]
                elif magic == M_CTX or magic == M_CTJ or magic == M_CTY:
                    if len(buf) < 84: break
                    clen = struct.unpack_from('<I', buf, 80)[0]
                    if clen > 1280 * 720 * 2 + 4096: bad_record('bad picture record length %d' % clen)
                    if magic == M_CTY:   # raw YUV: length must match the sizes in the head, else the framing cannot be trusted
                        w, h, cx, cy = struct.unpack_from('<2I', buf, 8) + struct.unpack_from('<2I', buf, 64)
                        if cx != 4 or cy not in (1, 2, 4) or w % cx or h % cy or clen != w * h + 2 * (w // cx) * (h // cy): bad_record('bad CTY1 head w=%d h=%d cx=%d cy=%d clen=%d' % (w, h, cx, cy, clen))
                    if len(buf) < 84 + clen: break
                    with open(LATEST + '.tmp', 'wb') as f: f.write(buf[:84 + clen])
                    os.replace(LATEST + '.tmp', LATEST)
                    st_pics += 1; st_bytes += 84 + clen
                    del buf[:84 + clen]
                else:
                    bad_record('bad record magic 0x%08x' % magic)
                if not got_any:
                    got_any = True
                    log('EVENT stream-up')
    finally:
        if p is not None: p.kill(); p.wait()
        else:
            os.close(fd)
            adb_sh(KILL_SERIAL)   # stop the detached sender; a failure raises and is logged by main, and the next start kills the old pid first

def main():
    os.makedirs(LOGDIR, exist_ok=True)
    log('EVENT service-start pid=%d' % os.getpid())
    while True:
        try:
            why = stream_once()
        except (OSError, ValueError) as e:
            why = 'error %r' % (e,)
        log('EVENT stream-down %s; retry in 3 s' % why)
        time.sleep(3)   # adb unplugged: log line only when the stream (re)ends, one per 3 s at most

if __name__ == '__main__':
    main()
