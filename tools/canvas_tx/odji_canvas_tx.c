/* odji_canvas_tx - goggles-side canvas sender (freestanding aarch64, static, raw syscalls, no libc).
 * Reads /data/local/tmp/odji/sdr-canvas.bin (64-byte header, seq u32 at byte 12, then WxH u32 0xAARRGGBB LE),
 * converts to RGB565, compresses with the LZ4 *block format* (own small encoder written for this tool; the format is
 * the public LZ4 block spec, BSD-2, (c) Yann Collet, https://github.com/lz4/lz4 ) and writes records to stdout:
 *   u32 magic 'CTX1'(0x31585443) | u32 seq | u32 w | u32 h | 64 B canvas header | u32 clen | clen bytes LZ4 block
 *   (decompressed = w*h u16 LE RGB565, row-major).
 * JPEG record (default since 2026-12-10, option -q N = JPEG quality 1..100, default 90; -q 0 = old CTX1/LZ4): same 84-byte head as CTX1 but magic
 *   'CTJ1'(0x314a5443), clen bytes = one baseline JPEG of the w*h picture (stb_image_write.h v1.16 by Sean Barrett, public domain / MIT, in this folder).
 *   Why: a CTX1 picture is ~330 KB and every byte through adbd costs the daemon pictures/s (research/stream-data-1210.md).
 * Option -s SHMPATH (2026-12-10): read AnalG3N's shared-memory picture buffer directly instead of the canvas file that the shm2canvas bridge writes
 *   (saves the bridge process, ~0.58 core). Layout (sdr_shm_buf of AnalG3N sdr/s2_sdr_daemon.c, GPL-3.0-or-later; same facts shm2canvas.c uses):
 *   64 B header u32 words {0 magic 0x53484d32 "2MHS", 1 w, 2 h, 3 seq (commit counter, written last), 4 active slot, 5 mode, 6 freq MHz, 7 signal dB, 8 ant,
 *   9 hsync score, 10-11 u64 timestamp, 12 dirty y0, 13 dirty y1, 14 flags (bit3 = cvbs lock), 15 reserved}, then 2 slots of w*h u32 0xAARRGGBB.
 *   The sender builds the same 64 B canvas header the bridge made (word 3 seq, 4 mode, 5 freq, 6 sig, 7 ant, 8 hsync, 9 commits seen, 10 commits with
 *   lock flag, 11 torn copies) so the viewer, CTJ1 records and goggles_snap are unchanged. New picture = seq differs; torn read = seq or active slot changed
 *   while copying (counted in word 11, re-copied). Waits for a new commit with a futex on seq (the daemon does FUTEX_WAKE on every commit), no polling.
 *   Words 9/10 count commits this sender SAW (not those during a JPEG encode); use their ratio (lock %) and Delta seq for pictures/s.
 *   STA1 gets extra tokens shm=0/1 shm_seen shm_lock shm_torn shm_bad (bad header). If the daemon restarts (new shm file) the sender maps the new file at the next status tick.
 * Raw YUV record (option -y CM, 2026-12-10; C = horizontal chroma factor, must be 4; M = vertical chroma factor 1, 2 or 4; e.g. -y 42):
 *   same 84-byte head as CTX1/CTJ1 but magic 'CTY1'(0x31595443), canvas-header words 12 and 13 (record bytes 64 and 68) carry C and M (words 12/13 are
 *   zero in the other records), clen = w*h + 2*(w/C)*(h/M) bytes = planar Y (w*h, row-major), then U (w/C x h/M), then V (same size).
 *   Colour: BT.601 full range, 8 bit: Y = (77R+150G+29B+128)>>8 ; U = ((-43R-85G+128B)>>8)+128 ; V = ((128R-107G-21B)>>8)+128 (R,G,B of the
 *   box average of the C x M source block for U and V). Chosen 4x2 (160x180 chroma, 288,000 B/picture, 16.7 MB/s at 58/s): analog chroma is narrow-band
 *   horizontally (1/4 is plenty); vertically every analog line carries its own chroma, so 1/2 keeps colour edges clean at 80 % of the 21 MB/s ACM ceiling;
 *   -y 44 = 259,200 B (15.0 MB/s) is the lighter option. With -y the picture is converted straight from the shm slot (NEON, no 920 KB copy) and
 *   sent at every new commit unless -p MS is given (the service passes -p 0).
 * Second record type, about once per second (also when the picture does not change):
 *   u32 magic 'STA1'(0x31415453) | u32 len | len bytes of one text line "ms=<epoch ms> seq=<last sent canvas seq> ant=<canvas header byte 28>
 *   <every key=value of analog.status> <every key=value of timing.txt with a tm_ prefix>\n" (files read directly, no fork/exec).
 * Usage: odji_canvas_tx -r              one raw canvas file copy to stdout (lossless snapshot), then exit
 *        odji_canvas_tx                 stream live canvas, a record per new seq
 *        odji_canvas_tx -f FILE [-n N]  test: send FILE N times (default 100) with seq bumped, no waiting;
 *                                       prints ms/frame and bytes/frame to stderr at the end
 * SPDX-License-Identifier: BSD-2-Clause (encoder follows the LZ4 block spec) */
typedef unsigned char u8; typedef unsigned short u16; typedef unsigned int u32; typedef unsigned long u64;
#define CANVAS "/data/local/tmp/odji/sdr-canvas.bin"
#define MAXPIX (1280 * 720) /* GUARD: static buffer size; frames with w*h above it are refused with exit 2 (never truncated), 2026-12-07 */
#define STBI_WRITE_NO_STDIO              /* no files: JPEG goes out through a callback */
#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STB_IMAGE_WRITE_STATIC           /* unused PNG/BMP/TGA/HDR code is dropped by the compiler (they would need libc) */
#define STBIW_ASSERT(x) ((void)0)        /* stb only asserts internal table invariants; no libc assert here */
#include "stb_image_write.h"
static long sc(long n, long a, long b, long c, long d) {
    register long x8 __asm__("x8") = n, x0 __asm__("x0") = a, x1 __asm__("x1") = b, x2 __asm__("x2") = c, x3 __asm__("x3") = d;
    __asm__ volatile("svc 0" : "+r"(x0) : "r"(x8), "r"(x1), "r"(x2), "r"(x3) : "memory", "cc");
    return x0;
}
void *memcpy(void *d, const void *s, unsigned long n) { u8 *a = d; const u8 *b = s; while (n--) *a++ = *b++; return d; }
void *memset(void *d, int c, unsigned long n) { u8 *a = d; while (n--) *a++ = c; return d; }
static long openr(const char *p) { return sc(56, -100, (long)p, 0, 0); }
static long pr(long fd, void *b, long n, long off) { return sc(67, fd, (long)b, n, off); }
static void cl(long fd) { sc(57, fd, 0, 0, 0); }
static void sleep_ns(long ns) { long ts[2] = {0, ns}; sc(101, (long)ts, 0, 0, 0); }
static u64 now_ns(void) { long ts[2]; sc(113, 1, (long)ts, 0, 0); return (u64)ts[0] * 1000000000ul + ts[1]; }
static int wr_all(const void *bb, long n) { const u8 *b = bb; while (n > 0) { long r = sc(64, 1, (long)b, n, 0); if (r <= 0) return -1; b += r; n -= r; } return 0; }
static void err(const char *s) { long n = 0; while (s[n]) n++; sc(64, 2, (long)s, n, 0); }
static void errnum(u64 v) { char t[24]; int i = 23; t[i] = 0; do { t[--i] = '0' + v % 10; v /= 10; } while (v); err(t + i); }

static u16 pix[MAXPIX];
static u8 cbuf[MAXPIX * 2 + MAXPIX / 128 + 64];
static u32 htab[1 << 13];
static u8 frame[64 + MAXPIX * 4];
static u8 rgb[MAXPIX * 3];            /* R,G,B bytes for the JPEG encoder (canvas is B,G,R,A in memory) */
static u8 jbuf[MAXPIX * 2]; static long jlen, jfull; /* JPEG output; GUARD: a JPEG bigger than 2 bytes/pixel is refused with exit 2 (never truncated) */
static int jpeg_q = 90;               /* -q N: JPEG quality; 0 = send the old LZ4 RGB565 record */
static void jwrite(void *ctx, void *d, int n) { (void)ctx; if (jlen + n > (long)sizeof jbuf) { jfull = 1; return; } memcpy(jbuf + jlen, d, n); jlen += n; }

static inline u32 ld32(const u8 *p) { u32 v; memcpy(&v, p, 4); return v; }
static u8 *emit(u8 *op, const u8 *lit, long ll, long off, long ml) { /* ml >= 4, or 0 = last literals only */
    u8 *tok = op++;
    if (ll >= 15) { long r = ll - 15; *tok = 15 << 4; while (r >= 255) { *op++ = 255; r -= 255; } *op++ = r; } else *tok = ll << 4;
    memcpy(op, lit, ll); op += ll;
    if (!ml) return op;
    op[0] = off; op[1] = off >> 8; op += 2;
    ml -= 4;
    if (ml >= 15) { long r = ml - 15; *tok |= 15; while (r >= 255) { *op++ = 255; r -= 255; } *op++ = r; } else *tok |= ml;
    return op;
}
/* LZ4 block encoder: greedy, one 8192-entry hash table, skip acceleration as in the reference "fast" mode */
static long lz4c(const u8 *src, long n, u8 *dst) {
    const u8 *ip = src, *anchor = src, *end = src + n;
    const u8 *mflimit = end - 12, *matchlimit = end - 5;
    u8 *op = dst;
    memset(htab, 0, sizeof htab);
    if (n >= 13) for (;;) {
        const u8 *match; u32 skip = 32;
        const u8 *fwd = ip + 1;
        ip = fwd;
        if (ip > mflimit) goto last; /* LZ4 spec: a match must START at least 12 bytes before the end (was unchecked here: ~0.3 % of noisy frames came out undecodable by liblz4, 2026-12-10) */
        for (;;) {
            u32 h = (ld32(ip) * 2654435761u) >> 19;
            match = src + htab[h]; htab[h] = ip - src;
            if (match < ip && ip - match <= 65535 && ld32(match) == ld32(ip)) break;
            ip += skip++ >> 5;
            if (ip > mflimit) goto last;
        }
        while (ip > anchor && match > src && ip[-1] == match[-1]) { ip--; match--; }
        {
            long ml = 4; const u8 *a = ip + 4, *b = match + 4;
            while (a < matchlimit && *a == *b) { a++; b++; ml++; }
            op = emit(op, anchor, ip - anchor, ip - match, ml);
            ip = anchor = a;
        }
        if (ip > mflimit) break;
    }
last:
    op = emit(op, anchor, end - anchor, 0, 0);
    return op - dst;
}

static void to565(const u32 *s, u16 *d, long n) {
    for (long i = 0; i < n; i++) { u32 v = s[i]; d[i] = ((v >> 8) & 0xf800) | ((v >> 5) & 0x07e0) | ((v >> 3) & 0x1f); }
}

struct rec { u32 magic, seq, w, h; u32 hdr[16]; u32 clen; };
static struct rec R;
static u64 t_conv, t_comp; static u64 bytes_out;

/* ---- raw YUV record 'CTY1' (-y CM) ---- */
static int yuv_cy;                         /* 0 = off; else vertical chroma factor (1, 2 or 4); horizontal factor is always 4 */
static u8 yrec[84 + 640 * 360 * 3];        /* whole record in one buffer = one write(): 84 B head + Y + U + V (max size: 4:4:4 of 640x360, never reached with C=4) */
static long ylen;                          /* bytes in yrec for the current picture */
/* yuv_convert is in yuv_neon.c (arm_neon.h and the host stdlib.h that stb pulls in cannot be included in one file): */
void yuv_convert(const u8 *src, long w, long h, int cy, u8 *Y, u8 *U, u8 *V);
static void yuv_check(long w, long h) {  /* GUARD: sizes the converter cannot do are refused with exit 2 (never a garbled picture) */
    if (w % 16 || h % yuv_cy || w * h * 3 > (long)sizeof yrec - 84) { err("odji_canvas_tx: -y: picture size not supported (w multiple of 16, h multiple of the vertical chroma factor, w*h <= 640*360 area)\n"); sc(93, 2, 0, 0, 0); }
}
static void yuv_fill(const u8 *argb, long w, long h) {
    yuv_check(w, h);
    long cw = w / 4, ch = h / yuv_cy;
    u8 *Y = yrec + 84, *U = Y + w * h, *V = U + cw * ch;
    yuv_convert(argb, w, h, yuv_cy, Y, U, V);
    ylen = 84 + w * h + 2 * cw * ch;
}
static void yuv_head(const u32 *hdr, u32 seq, long w, long h) { /* hdr = 16-word canvas header */
    u32 *r = (u32 *)yrec;
    r[0] = 0x31595443 /* 'CTY1' */; r[1] = seq; r[2] = w; r[3] = h;
    memcpy(r + 4, hdr, 64); r[4 + 3] = seq; r[4 + 12] = 4; r[4 + 13] = yuv_cy; /* canvas words 12/13 = chroma factors */
    r[20] = ylen - 84; /* clen */
}

/* convert + compress + write the frame in `frame` (header + argb); seq override if seqo != 0xffffffff */
static int send_frame(u32 seqo) {
    u32 *h = (u32 *)frame;
    if (h[0] != 0x5244534f) return 1;
    u32 w = h[1], hh = h[2];
    if (!w || !hh || (u64)w * hh > MAXPIX) { err("odji_canvas_tx: frame too big or bad header\n"); sc(93, 2, 0, 0, 0); }
    long n = (long)w * hh;
    u64 t0 = now_ns();
    if (yuv_cy) { /* raw YUV record */
        yuv_fill(frame + 64, w, hh); yuv_head(h, seqo != 0xffffffffu ? seqo : h[3], w, hh);
        u64 t1 = now_ns(); t_conv += t1 - t0;
        if (wr_all(yrec, ylen)) return -1;
        bytes_out += ylen; return 0;
    }
    u64 t1 = t0;
    const u8 *pay = cbuf; long cl_; u32 magic = 0x31585443; /* 'CTX1' */
    if (jpeg_q) {
        const u8 *src = frame + 64; /* 0xAARRGGBB LE = bytes B,G,R,A */
        for (long i = 0; i < n; i++) { rgb[3 * i] = src[4 * i + 2]; rgb[3 * i + 1] = src[4 * i + 1]; rgb[3 * i + 2] = src[4 * i]; }
        t1 = now_ns(); jlen = 0; jfull = 0;
        if (!stbi_write_jpg_to_func(jwrite, 0, (int)w, (int)hh, 3, rgb, jpeg_q) || jfull) { err("odji_canvas_tx: JPEG encode failed or output over limit\n"); sc(93, 2, 0, 0, 0); }
        pay = jbuf; cl_ = jlen; magic = 0x314a5443; /* 'CTJ1' */
    } else {
        to565((const u32 *)(frame + 64), pix, n); t1 = now_ns();
        cl_ = lz4c((const u8 *)pix, n * 2, cbuf);
    }
    u64 t2 = now_ns();
    t_conv += t1 - t0; t_comp += t2 - t1;
    R.magic = magic; R.seq = seqo != 0xffffffffu ? seqo : h[3]; R.w = w; R.h = hh;
    memcpy(R.hdr, frame, 64); R.hdr[3] = R.seq; R.clen = cl_;
    if (wr_all(&R, sizeof R) || wr_all(pay, cl_)) return -1;
    bytes_out += sizeof R + cl_;
    return 0;
}

/* ---- direct AnalG3N shared-memory source (-s PATH) ---- */
static long sc6(long n, long a, long b, long c, long d, long e, long f) {
    register long x8 __asm__("x8") = n, x0 __asm__("x0") = a, x1 __asm__("x1") = b, x2 __asm__("x2") = c, x3 __asm__("x3") = d, x4 __asm__("x4") = e, x5 __asm__("x5") = f;
    __asm__ volatile("svc 0" : "+r"(x0) : "r"(x8), "r"(x1), "r"(x2), "r"(x3), "r"(x4), "r"(x5) : "memory", "cc");
    return x0;
}
#define SHM_W 640
#define SHM_H 360
#define SHM_SIZE (64 + 2 * SHM_W * SHM_H * 4)   /* header + 2 slots of 640x360 ARGB = 1843264 B, same as the daemon's sdr_shm_buf */
struct shm { u32 magic, w, h; volatile u32 seq; volatile u32 active; u32 mode, freq, sig, ant, hs; u64 ts; u32 y0, y1; volatile u32 flags; u32 r3; u32 px[2][SHM_W * SHM_H]; };
static const char *shm_path; static struct shm *shm; static u64 shm_ino;
static u32 shm_seen, shm_locked, shm_torn, shm_bad;   /* canvas header words 9, 10, 11 */
static void shm_note(u32 s) { u32 fl = shm->flags; if (shm->seq == s) { shm_seen++; if (fl & 8u) shm_locked++; } } /* count one observed commit (flags read, seq re-checked) */
/* map the shm file; 1 = mapped (new or changed file), 0 = nothing new (a missing file keeps the old mapping) */
static int shm_map(void) {
    long fd = sc(56, -100, (long)shm_path, 0 /*O_RDONLY*/, 0);
    if (fd < 0) return 0; /* daemon not up (yet) or between restarts: status lines still flow, STA1 shm=0/old seq shows it */
    u64 st[18]; /* struct stat (aarch64, 128 B): st_ino at byte 8, st_size at byte 48 */
    if (sc(80 /*fstat*/, fd, (long)st, 0, 0) < 0) { cl(fd); err("odji_canvas_tx: -s: fstat failed\n"); sc(93, 2, 0, 0, 0); }
    u64 ino = st[1], size = st[6];
    if (shm && ino == shm_ino) { cl(fd); return 0; }
    if (size < SHM_SIZE) { cl(fd); return 0; } /* daemon is still sizing the file; try at the next tick */
    long m = sc6(222 /*mmap*/, 0, SHM_SIZE, 1 /*PROT_READ*/, 1 /*MAP_SHARED*/, fd, 0);
    cl(fd);
    if (m < 0 && m > -4096) { err("odji_canvas_tx: -s: mmap failed\n"); sc(93, 2, 0, 0, 0); }
    if (shm) sc(215 /*munmap*/, (long)shm, SHM_SIZE, 0, 0);
    shm = (struct shm *)m; shm_ino = ino;
    return 1;
}
/* copy the active slot into frame[] (canvas layout), torn-read checked; 0 ok, -1 not ready / no consistent copy after 5 tries (caller retries at the next commit) */
static int shm_grab(u32 *seq) {
    for (int t = 0; t < 5; t++) {
        u32 s = shm->seq, a = shm->active, mode = shm->mode, freq = shm->freq, sig = shm->sig, ant = shm->ant, hs = shm->hs;
        if (shm->magic != 0x53484d32 /* daemon SDR_SHM_MAGIC "2MHS" */ || shm->w != SHM_W || shm->h != SHM_H) { shm_bad++; return -1; }
        if (a > 1) a = 0;
        const volatile u64 *b = (const volatile u64 *)shm->px[a]; u64 *d = (u64 *)(frame + 64);
        for (long i = 0; i < SHM_W * SHM_H / 2; i++) d[i] = b[i];
        if (shm->seq != s || shm->active != a) { shm_torn++; continue; } /* daemon committed while copying */
        u32 *h = (u32 *)frame;
        h[0] = 0x5244534f; h[1] = SHM_W; h[2] = SHM_H; h[3] = s; h[4] = mode; h[5] = freq; h[6] = sig; h[7] = ant; h[8] = hs;
        h[9] = shm_seen; h[10] = shm_locked; h[11] = shm_torn; h[12] = h[13] = h[14] = h[15] = 0;
        *seq = s; return 0;
    }
    return -1;
}
/* -y: like shm_grab, but converts straight from the shm slot into yrec (no 920 KB copy). Same torn-read rule; 0 ok, -1 not ready / kept tearing */
static int shm_grab_yuv(u32 *seq) {
    for (int t = 0; t < 5; t++) {
        u32 s = shm->seq, a = shm->active, mode = shm->mode, freq = shm->freq, sig = shm->sig, ant = shm->ant, hs = shm->hs;
        if (shm->magic != 0x53484d32 /* daemon SDR_SHM_MAGIC "2MHS" */ || shm->w != SHM_W || shm->h != SHM_H) { shm_bad++; return -1; }
        if (a > 1) a = 0;
        __atomic_thread_fence(__ATOMIC_ACQUIRE);
        yuv_fill((const u8 *)shm->px[a], SHM_W, SHM_H);
        __atomic_thread_fence(__ATOMIC_ACQUIRE);
        if (shm->seq != s || shm->active != a) { shm_torn++; continue; } /* daemon committed while converting */
        u32 h[16] = {0x5244534f, SHM_W, SHM_H, s, mode, freq, sig, ant, hs, shm_seen, shm_locked, shm_torn, 0, 0, 0, 0};
        yuv_head(h, s, SHM_W, SHM_H);
        *seq = s; return 0;
    }
    return -1;
}
/* wait (futex on seq, shared) until seq != cur or `ns` elapsed; the daemon wakes it on every commit */
static void shm_wait(u32 cur, long ns) {
    long ts[2] = {ns / 1000000000L, ns % 1000000000L};
    long r = sc(98 /*futex*/, (long)&shm->seq, 0 /*FUTEX_WAIT, shared*/, cur, (long)ts);
    if (r < 0 && r != -11 /*EAGAIN: seq already changed*/ && r != -110 /*ETIMEDOUT*/ && r != -4 /*EINTR*/) { err("odji_canvas_tx: -s: futex wait failed, errno "); errnum((u64)-r); err("\n"); sc(93, 2, 0, 0, 0); }
}

static long slurp(const char *path, u32 *seq) { /* whole canvas into frame[]; 0 ok, <0 error; retries on a torn read */
    for (int t = 0; t < 5; t++) {
        long fd = openr(path);
        if (fd < 0) return -1;
        u32 s0, s1; long got = pr(fd, frame, 64, 0);
        if (got != 64) { cl(fd); return -2; }
        s0 = ((u32 *)frame)[3];
        u32 w = ((u32 *)frame)[1], hh = ((u32 *)frame)[2];
        if (((u32 *)frame)[0] != 0x5244534f || !w || !hh || (u64)w * hh > MAXPIX) { cl(fd); return -3; }
        long want = (long)w * hh * 4, off = 0;
        while (off < want) { long r = pr(fd, frame + 64 + off, want - off, 64 + off); if (r <= 0) break; off += r; }
        got = pr(fd, &s1, 4, 12);
        cl(fd);
        if (off == want && got == 4 && s1 == s0) { *seq = s0; return 0; }
    }
    return -4;
}

static u64 pic_min_ns = 250000000ull; /* at most one picture per 250 ms (4/s); option -p MS. Measured 2026-12-10: 25 pictures/s sent cost the daemon ~10 pictures/s, 10/s cost ~6, 4/s cost ~2 */
#define STA_PERIOD_NS 1000000000ull /* status record interval */
#define STATUS "/data/local/tmp/odji/analog.status"
#define TIMING "/data/local/tmp/odji/timing.txt"
static char sta[8192 + 64]; static long sta_n;
static void sput(const char *s, long n) { if (sta_n + n < (long)sizeof sta - 2) { memcpy(sta + sta_n, s, n); sta_n += n; } }
static void snum(u64 v) { char t[24]; int i = 23; t[i] = 0; do { t[--i] = '0' + v % 10; v /= 10; } while (v); sput(t + i, 23 - i); }
static void sstr(const char *s) { long n = 0; while (s[n]) n++; sput(s, n); }
/* append every whitespace-separated token that contains '=' from file (tokens without '=' like "fix12" are dropped), each with prefix */
static void sfile(const char *path, const char *prefix) {
    static char buf[4096]; long fd = openr(path), n;
    if (fd < 0) { sstr("GUARD_missing_"); sstr(prefix[0] ? "timing=" : "status="); snum((u64)-fd); sput(" ", 1); return; }
    n = pr(fd, buf, sizeof buf, 0); cl(fd);
    if (n <= 0) { sstr("GUARD_empty_"); sstr(prefix[0] ? "timing=" : "status="); snum((u64)(n < 0 ? -n : 0)); sput(" ", 1); return; }
    if (n == (long)sizeof buf) { sstr("GUARD_trunc_"); sstr(prefix[0] ? "timing=1 " : "status=1 "); } /* GUARD: file larger than buf: tail dropped, flagged in the line */
    for (long i = 0; i < n;) {
        while (i < n && (buf[i] == ' ' || buf[i] == '\n' || buf[i] == '\t')) i++;
        long j = i, eq = 0; while (j < n && buf[j] != ' ' && buf[j] != '\n' && buf[j] != '\t') { if (buf[j] == '=') eq = 1; j++; }
        if (eq) { sstr(prefix); sput(buf + i, j - i); sput(" ", 1); }
        i = j;
    }
}
static int send_sta(u32 seq, u32 ant) {
    long ts[2]; sc(113, 0, (long)ts, 0, 0); /* clock 0 = CLOCK_REALTIME */
    sta_n = 0; sstr("ms="); snum((u64)ts[0] * 1000 + ts[1] / 1000000); sstr(" seq="); snum(seq); sstr(" ant="); snum(ant); sput(" ", 1);
    if (shm_path) { sstr("shm="); snum(shm != 0); sstr(" shm_seen="); snum(shm_seen); sstr(" shm_lock="); snum(shm_locked); sstr(" shm_torn="); snum(shm_torn); sstr(" shm_bad="); snum(shm_bad); sput(" ", 1); } /* -s only */
    sfile(STATUS, ""); sfile(TIMING, "tm_");
    sta[sta_n - 1] = '\n'; /* last space becomes the newline */
    u32 hd[2] = {0x31415453, (u32)sta_n};
    if (wr_all(hd, 8) || wr_all(sta, sta_n)) return -1;
    return 0;
}

static int peekseq_wait(u32 *last, u64 next_sta) { /* poll header seq until it differs from *last (0) or the status tick is due (1) */
    for (;;) {
        long fd = openr(CANVAS);
        if (fd >= 0) { u32 h[4]; long g = pr(fd, h, 16, 0); cl(fd); if (g == 16 && h[0] == 0x5244534f && h[3] != *last) return 0; }
        if (now_ns() >= next_sta) return 1;
        sleep_ns(3000000);
    }
}

int main(int argc, char **argv) {
    const char *file = 0; long cnt = 100; int snap = 0;
    for (int i = 1; i < argc && argv[i][0] == '-' && argv[i][1] == 'r'; i++) snap = 1; /* -r takes no value, so it must come first */
    for (int i = 1 + snap; i + 1 < argc; i += 2) {
        if (argv[i][1] == 'f') file = argv[i + 1];
        else if (argv[i][1] == 's') shm_path = argv[i + 1]; /* -s SHMPATH: read AnalG3N shared memory directly (no bridge) */
        else if (argv[i][1] == 'p') { u64 v = 0; for (const char *q = argv[i + 1]; *q; q++) v = v * 10 + (*q - '0'); pic_min_ns = v * 1000000ull; } /* -p MS: min ms between pictures */
        else if (argv[i][1] == 'q') { jpeg_q = 0; for (const char *q = argv[i + 1]; *q; q++) jpeg_q = jpeg_q * 10 + (*q - '0'); if (jpeg_q > 100) { err("odji_canvas_tx: -q must be 0..100\n"); return 1; } } /* JPEG quality, 0 = LZ4 CTX1 */
        else if (argv[i][1] == 'y') { const char *q = argv[i + 1]; if (q[0] != '4' || (q[1] != '1' && q[1] != '2' && q[1] != '4') || q[2]) { err("odji_canvas_tx: -y must be 41, 42 or 44\n"); return 1; } yuv_cy = q[1] - '0'; } /* raw YUV record, chroma factors C=4 and M */
        else if (argv[i][1] == 'n') { cnt = 0; for (const char *p = argv[i + 1]; *p; p++) cnt = cnt * 10 + (*p - '0'); }
    }
    if (snap) { /* -r: one raw canvas (64 B header + w*h u32, torn-read checked by slurp) to stdout, then exit; used by tools/goggles_snap */
        u32 s;
        if (shm_path) { shm_map(); if (!shm || shm_grab(&s)) { err("odji_canvas_tx: -r -s: no consistent picture in shm\n"); return 1; } return wr_all(frame, 64 + SHM_W * SHM_H * 4) ? 1 : 0; }
        if (slurp(CANVAS, &s)) { err("odji_canvas_tx: -r: cannot read a consistent canvas\n"); return 1; }
        return wr_all(frame, 64 + (long)((u32 *)frame)[1] * ((u32 *)frame)[2] * 4) ? 1 : 0;
    }
    if (file) {
        u32 s;
        if (slurp(file, &s)) { err("odji_canvas_tx: cannot read test file\n"); return 1; }
        u64 t0 = now_ns();
        for (long i = 0; i < cnt; i++) { if (send_frame(s + 1 + i)) return 1; }
        u64 dt = now_ns() - t0;
        err("frames "); errnum(cnt); err(" us/frame "); errnum(dt / 1000 / cnt); err(" (convert "); errnum(t_conv / 1000 / cnt);
        err(" compress "); errnum(t_comp / 1000 / cnt); err(") bytes/frame "); errnum(bytes_out / cnt); err("\n");
        return 0;
    }
    u32 last = 0xffffffffu, ant = 0; u64 next_sta = now_ns(), next_pic = 0;
    if (shm_path) {
        u32 seen_seq = 0xffffffffu; shm_map();
        for (;;) {
            u64 n = now_ns();
            if (n >= next_sta) { /* status tick: also notice a restarted daemon (new shm file) */
                if (shm_map() == 1) { last = 0xffffffffu; seen_seq = 0xffffffffu; }
                if (send_sta(last, ant) < 0) return 0; next_sta = now_ns() + STA_PERIOD_NS; continue;
            }
            if (!shm) { sleep_ns(100000000L); continue; } /* no shm file yet: wait, status lines go on */
            u32 s = shm->seq;
            if (s != seen_seq) { shm_note(s); seen_seq = s; }
            if (s != last && n >= next_pic) {
                u32 g;
                if (yuv_cy) { if (shm_grab_yuv(&g) == 0) { last = g; ant = ((u32 *)yrec)[4 + 7]; next_pic = now_ns() + pic_min_ns; if (wr_all(yrec, ylen)) return 0; continue; } sleep_ns(2000000); continue; }
                if (shm_grab(&g) == 0) { last = g; ant = frame[28]; next_pic = now_ns() + pic_min_ns; if (send_frame(0xffffffffu) < 0) return 0; continue; }
                sleep_ns(2000000); continue; /* header not valid yet / copy kept tearing: retry shortly, never spin */
            }
            u64 until = next_sta; if (s != last && next_pic < until) until = next_pic; /* picture waiting for the rate limit */
            n = now_ns(); if (until > n) shm_wait(s, (long)(until - n));
        }
    }
    for (;;) {
        { u64 n = now_ns(), until = next_pic < next_sta ? next_pic : next_sta; if (n < until) sleep_ns(until - n); } /* picture rate limit: sending 25 pictures/s cost the daemon about 10 pictures/s (measured 2026-12-10) */
        if (peekseq_wait(&last, next_sta) == 0) {
            u32 s;
            if (slurp(CANVAS, &s)) continue; /* torn/short read: the next poll retries (daemon was mid-write) */
            last = s; ant = frame[28];
            next_pic = now_ns() + pic_min_ns;
            if (send_frame(0xffffffffu) < 0) return 0; /* stdout closed: viewer went away */
        }
        if (now_ns() >= next_sta) { if (send_sta(last, ant) < 0) return 0; next_sta = now_ns() + STA_PERIOD_NS; }
    }
}

__asm__(".globl _start\n_start:\n mov x0, sp\n and sp, x0, #-16\n bl cstart\n");
void cstart(long *sp) { int argc = sp[0]; char **argv = (char **)(sp + 1); sc(93, main(argc, argv), 0, 0, 0); for (;;) {} }
