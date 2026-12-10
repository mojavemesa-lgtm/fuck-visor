/* shm2canvas - goggles-side bridge for the AnalG3N daemon test (receive only, nothing leaves the goggles).
 * AnalG3N's daemon draws pictures into a shared-memory double buffer /tmp/odji-sdr-shm.bin (header 64 B + 2 x 640x360 ARGB,
 * seq at byte 12, active slot at byte 16, mode/freq/signal/ant/hsync/flags in the header) and writes only a 64 B sentinel to its canvas file.
 * This tool copies the active slot into a full canvas file in OUR layout (64 B header + 640x360 ARGB) whenever seq changes, so our sender,
 * goggles_snap and the pps measurers work unchanged.  Usage: shm2canvas OUT_CANVAS_PATH   (tmp file = OUT + ".tmp", renamed = atomic)
 * Header words written (u32 index): 0 magic 'OSDR' 0x5244534f, 1 w, 2 h, 3 seq (= daemon commit counter), 4 mode, 5 freq MHz, 6 signal dB,
 * 7 ant_sel, 8 hsync_score, 9 = commits seen by this bridge, 10 = commits with the daemon's cvbs-lock flag (flags bit3), 11 = torn copies retried.
 * Own freestanding aarch64 code, written for this test (2026-12-10); layout facts read from AnalG3N sdr/s2_sdr_daemon.c (GPL-3.0-or-later).
 * GUARD: the start-up wait for the daemon's shm file (up to 120 s, then exits with a printed error) - the daemon creates it a few s after its first analog command; 2026-12-10.
 * The torn-copy retry is normal logic (a counted re-read of a newer picture), not a hidden cap: the count is in header word 11. */
typedef unsigned int u32; typedef unsigned long u64;
static long sc(long n, long a, long b, long c, long d, long e, long f) {
    register long x8 __asm__("x8") = n; register long x0 __asm__("x0") = a, x1 __asm__("x1") = b, x2 __asm__("x2") = c,
        x3 __asm__("x3") = d, x4 __asm__("x4") = e, x5 __asm__("x5") = f;
    __asm__ volatile("svc 0" : "+r"(x0) : "r"(x8), "r"(x1), "r"(x2), "r"(x3), "r"(x4), "r"(x5) : "memory", "cc"); return x0; }
#define W 640
#define H 360
struct shm { u32 magic, w, h; volatile u32 seq; volatile u32 active; u32 mode, freq, sig, ant, hs; u64 ts; u32 y0, y1, flags, r3; u32 px[2][W*H]; };
static u32 hdr[16]; static u32 buf[W*H];
static void err(const char *s) { long n = 0; while (s[n]) n++; sc(64, 2, (long)s, n, 0, 0, 0); }
static int wall(long fd, const void *p, long n) { const char *c = p; while (n > 0) { long w = sc(64, fd, (long)c, n, 0, 0, 0); if (w <= 0) return -1; c += w; n -= w; } return 0; }
static void cpy(void *d, const volatile void *s, long n) { u64 *a = d; const volatile u64 *b = s; for (long i = 0; i < n / 8; i++) a[i] = b[i]; }
static void nap(long ns) { struct { long s, n; } ts = {ns / 1000000000L, ns % 1000000000L}; sc(101, (long)&ts, 0, 0, 0, 0, 0); } /* nanosleep */
int main(int argc, char **argv) {
    if (argc < 2) { err("usage: shm2canvas OUT\n"); return 2; }
    static char tmp[256]; long l = 0; while (argv[1][l] && l < 240) { tmp[l] = argv[1][l]; l++; } tmp[l++] = '.'; tmp[l++] = 't'; tmp[l++] = 'm'; tmp[l++] = 'p'; tmp[l] = 0;
    long fd; int tries = 0; /* GUARD: start-up wait, see header */
    while ((fd = sc(56, -100, (long)"/tmp/odji-sdr-shm.bin", 2 /*O_RDWR*/, 0, 0, 0)) < 0) { nap(1000000000L); if (++tries > 120) { err("shm2canvas: no shm file\n"); return 1; } }
    struct shm *m = (struct shm *)sc(222 /*mmap*/, 0, sizeof(struct shm), 3 /*PROT_READ|PROT_WRITE*/, 1 /*MAP_SHARED*/, fd, 0);
    if ((long)m < 0 && (long)m > -4096) { err("shm2canvas: mmap failed\n"); return 1; }
    u32 last = 0, seen = 0, locked = 0, torn = 0;
    for (;;) {
        u32 s = m->seq;
        if (s == last) { nap(1500000); continue; } /* poll every 1.5 ms */
        u32 a = m->active, fl = m->flags; if (a > 1) a = 0;
        cpy(buf, m->px[a], W * H * 4);
        if (m->seq != s || m->active != a) { torn++; continue; } /* daemon committed a newer picture while copying: retry on that one */
        last = s; seen++; if (fl & 8u) locked++;
        hdr[0] = 0x5244534f; hdr[1] = W; hdr[2] = H; hdr[3] = s; hdr[4] = m->mode; hdr[5] = m->freq; hdr[6] = m->sig; hdr[7] = m->ant; hdr[8] = m->hs;
        hdr[9] = seen; hdr[10] = locked; hdr[11] = torn;
        long o = sc(56, -100, (long)tmp, 0x241 /*O_WRONLY|O_CREAT|O_TRUNC*/, 0644, 0, 0);
        if (o < 0) { err("shm2canvas: open tmp failed\n"); return 1; }
        if (wall(o, hdr, 64) || wall(o, buf, W * H * 4)) { err("shm2canvas: write failed\n"); return 1; }
        sc(57, o, 0, 0, 0, 0, 0);
        if (sc(38 /*renameat*/, -100, (long)tmp, -100, (long)argv[1], 0, 0) < 0) { err("shm2canvas: rename failed\n"); return 1; }
    }
}
void cstart(long *sp) { int argc = sp[0]; char **argv = (char **)(sp + 1); sc(93, main(argc, argv), 0, 0, 0, 0, 0); for (;;) {} }
__asm__(".globl _start\n_start:\n mov x0, sp\n and sp, x0, #-16\n bl cstart\n");
