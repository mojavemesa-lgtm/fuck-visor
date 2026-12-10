/* shmstat - goggles-side commit counter for the AnalG3N daemon (receive only, nothing leaves the goggles, read-only mapping use).
 * Watches the daemon shared memory /data/local/tmp/odji/tmp-sdr-shm.bin (header 64 B + 2 x 640x360 ARGB; seq at byte 12, active slot at byte 16)
 * and for every new commit (seq change) records 32 bytes: seq, ts_us low 32, flags, y0|(y1<<16), hash lo, hash hi (FNV-1a 64 of picture rows 24..339),
 * rows changed vs the previous commit (of rows 24..339, exact compare), mean abs green diff x16 vs previous commit (rows 24..339, every 4th pixel).
 * Usage: shmstat OUT SECONDS.  Runs SECONDS then writes OUT and exits (a normal, printed stop, not a hidden cap).  Freestanding aarch64, same recipe as shm2canvas.
 * Own code 2026-12-10; layout facts from AnalG3N sdr/s2_sdr_daemon.c (GPL-3.0-or-later). */
typedef unsigned int u32; typedef unsigned long u64;
static long sc(long n, long a, long b, long c, long d, long e, long f) {
    register long x8 __asm__("x8") = n; register long x0 __asm__("x0") = a, x1 __asm__("x1") = b, x2 __asm__("x2") = c,
        x3 __asm__("x3") = d, x4 __asm__("x4") = e, x5 __asm__("x5") = f;
    __asm__ volatile("svc 0" : "+r"(x0) : "r"(x8), "r"(x1), "r"(x2), "r"(x3), "r"(x4), "r"(x5) : "memory", "cc"); return x0; }
#define W 640
#define H 360
#define R0 24   /* first picture row hashed (skips the HUD text line at the top) */
#define R1 340  /* one past the last picture row hashed */
struct shm { u32 magic, w, h; volatile u32 seq; volatile u32 active; u32 mode, freq, sig, ant, hs; u64 ts; u32 y0, y1, flags, r3; u32 px[2][W*H]; };
static u32 buf[W*H], prev[W*H];
/* Vertical position of the white colour bar of our test pattern (bars x 92..158 wide for white, bars top rows, test strip below):
 * a row counts as bar when the mean red of 6 pixels at x=100..150 (step 10) is > 170 (of 255; white bar is ~190). bar_top = first such row,
 * bar_end = last such row (rows 0..319 only). Returns top | end<<16, 0xFFFF in a field when none found. */
static u32 bar_rows(const u32 *b) {
    int top = -1, end = -1;
    for (int y = 0; y < 320; y++) { int s = 0; for (int x = 100; x <= 150; x += 10) s += (int)((b[y * W + x] >> 16) & 255); if (s / 6 > 170) { if (top < 0) top = y; end = y; } }
    return (u32)(top < 0 ? 0xFFFF : top) | ((u32)(end < 0 ? 0xFFFF : end) << 16);
}
struct rec { u32 seq, ts, flags, y, hlo, hhi, rows, mad16, bars, dbg; }; /* bars = bar_top | bar_end<<16 (white bar, see bar_rows); dbg = header word reserved3 (debug builds put decoder values there, else 0) */
#define NDUMP 48
static u32 dump[NDUMP][W*H]; static u32 dump_seq[NDUMP];
static struct rec recs[1 << 15]; /* 32768 records = ~8 min at 67/s */
static void err(const char *s) { long n = 0; while (s[n]) n++; sc(64, 2, (long)s, n, 0, 0, 0); }
static void cpy(void *d, const volatile void *s, long n) { u64 *a = d; const volatile u64 *b = s; for (long i = 0; i < n / 8; i++) a[i] = b[i]; }
static void nap(long ns) { struct { long s, n; } ts = {ns / 1000000000L, ns % 1000000000L}; sc(101, (long)&ts, 0, 0, 0, 0, 0); }
static u64 now_s(void) { struct { long s, n; } ts; sc(113, 1 /*CLOCK_MONOTONIC*/, (long)&ts, 0, 0, 0, 0); return (u64)ts.s; }
int main(int argc, char **argv) {
    if (argc < 3) { err("usage: shmstat OUT SECONDS\n"); return 2; }
    long secs = 0; for (const char *p = argv[2]; *p; p++) secs = secs * 10 + (*p - 48);
    long fd = sc(56, -100, (long)"/data/local/tmp/odji/tmp-sdr-shm.bin", 0 /*O_RDONLY*/, 0, 0, 0);
    if (fd < 0) { err("shmstat: no shm file\n"); return 1; }
    struct shm *m = (struct shm *)sc(222 /*mmap*/, 0, sizeof(struct shm), 1 /*PROT_READ*/, 1 /*MAP_SHARED*/, fd, 0);
    if ((long)m < 0 && (long)m > -4096) { err("shmstat: mmap failed\n"); return 1; }
    long ndump_want = 0; if (argc > 3) for (const char *p = argv[3]; *p; p++) ndump_want = ndump_want * 10 + (*p - 48); /* optional 3rd arg: also keep the first N full pictures in OUT.pics */
    u32 last = m->seq, n = 0, torn = 0; u64 t0 = now_s(), tend = t0 + secs;
    while (now_s() < tend && n < (1 << 15)) {
        u32 s = m->seq;
        if (s == last) { nap(200000); continue; } /* poll every 0.2 ms */
        u32 dbg3 = m->r3; u32 a = m->active; u32 fl = m->flags, y0 = m->y0, y1 = m->y1; u64 ts = m->ts; if (a > 1) a = 0;
        cpy(buf, m->px[a], W * H * 4);
        if (m->seq != s || m->active != a) { torn++; last = s; continue; } /* newer commit during copy: counted, that commit is skipped (torn count printed at the end) */
        u64 h = 1469598103934665603UL; u32 rows = 0; u64 sad = 0; u64 cnt = 0;
        for (int y = R0; y < R1; y++) {
            int same = 1;
            for (int x = 0; x < W; x++) { u32 v = buf[y * W + x]; h = (h ^ v) * 1099511628211UL; if (v != prev[y * W + x]) same = 0; }
            if (!same) rows++;
            for (int x = 0; x < W; x += 4) { int g1 = (buf[y * W + x] >> 8) & 255, g0 = (prev[y * W + x] >> 8) & 255; sad += (u64)(g1 > g0 ? g1 - g0 : g0 - g1); cnt++; }
        }
        struct rec *r = &recs[n++]; r->seq = s; r->ts = (u32)ts; r->flags = fl; r->y = y0 | (y1 << 16); r->hlo = (u32)h; r->hhi = (u32)(h >> 32); r->rows = rows; r->mad16 = (u32)(sad * 16 / cnt); r->bars = bar_rows(buf); r->dbg = dbg3;
        cpy(prev, buf, W * H * 4); last = s;
        if (ndump_want && n <= (u32)ndump_want && n <= NDUMP) { cpy(dump[n - 1], buf, W * H * 4); dump_seq[n - 1] = s; }
    }
    long o = sc(56, -100, (long)argv[1], 0x241, 0644, 0, 0);
    if (o < 0) { err("shmstat: open out failed\n"); return 1; }
    long tot = n * (long)sizeof(struct rec), done = 0; const char *c = (const char *)recs;
    while (done < tot) { long w = sc(64, o, (long)(c + done), tot - done, 0, 0, 0); if (w <= 0) { err("shmstat: write failed\n"); return 1; } done += w; }
    sc(57, o, 0, 0, 0, 0, 0);
    if (ndump_want) { static char pn[256]; long l = 0; while (argv[1][l] && l < 240) { pn[l] = argv[1][l]; l++; } pn[l++] = 46; pn[l++] = 112; pn[l++] = 105; pn[l++] = 99; pn[l++] = 115; pn[l] = 0;
        long o2 = sc(56, -100, (long)pn, 0x241, 0644, 0, 0); if (o2 < 0) { err("shmstat: open pics failed\n"); return 1; }
        long k = n < (u32)ndump_want ? (long)n : ndump_want; if (k > NDUMP) k = NDUMP; long t2 = k * W * H * 4, d2 = 0; const char *c2 = (const char *)dump;
        while (d2 < t2) { long w = sc(64, o2, (long)(c2 + d2), t2 - d2, 0, 0, 0); if (w <= 0) { err("shmstat: write pics failed\n"); return 1; } d2 += w; } sc(57, o2, 0, 0, 0, 0, 0); }
    char msg[] = "shmstat: done, torn=0000\n"; msg[20] = 48 + (torn / 1000) % 10; msg[21] = 48 + (torn / 100) % 10; msg[22] = 48 + (torn / 10) % 10; msg[23] = 48 + torn % 10; err(msg);
    return 0;
}
void cstart(long *sp) { int argc = sp[0]; char **argv = (char **)(sp + 1); sc(93, main(argc, argv), 0, 0, 0, 0, 0); for (;;) {} }
__asm__(".globl _start\n_start:\n mov x0, sp\n and sp, x0, #-16\n bl cstart\n");
