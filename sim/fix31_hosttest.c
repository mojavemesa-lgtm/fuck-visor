/* fix11 host test (x86, pthreads): replays a synthetic/recorded FM-demod stream through the real
 * daemon demod+render path (same source, -DHOSTTEST) with set-workers 1 vs 2.
 * Build: see fix11_hosttest.sh.  Usage: fix11_hosttest [windows] [demod_extra_us] [capture_us] [dumpfile]
 * Models the capture thread loop of the daemon: dispatch(k-1) -> "USB capture" k (sleep) -> collect to nw-1. */
#include "s2_sdr_daemon_fix31.c"
/* libc headers clash with the daemon's freestanding type/struct definitions: declare by hand */
extern int printf(const char *, ...);
extern int atoi(const char *);
extern double sin(double), atan2(double, double);
extern int open(const char *, int, ...);
extern long read(int, void *, unsigned long);
extern int close(int);
extern int mkdir(const char *, unsigned);
extern int usleep(unsigned);
extern void *memset(void *, int, unsigned long);
extern void *memcpy(void *, const void *, unsigned long);
extern int pthread_create(unsigned long *, const void *, void *(*)(void *), void *);
extern int pthread_join(unsigned long, void **);

#define WIN_N 115200
static u8 g_frame[2][16 + WIN_N];
static volatile int g_stop;
static volatile u32 g_poll_bad, g_poll_max, g_poll_n, g_poll_back;

static void make_synth(u8 *f, int variant)
{
    u32 *info = (u32 *)f; info[0] = 2000; info[1] = 2000; info[2] = 0; info[3] = WIN_N;
    int8_t *b = (int8_t *)(f + 16);
    const int line = 983;                       /* 64 us at 15.36 MS/s */
    for (int i = 0; i < WIN_N; i++) {
        int x = (i + variant * 311) % line;
        int v;
        if (x < 72) v = -90;                    /* hsync tip (4.7 us) */
        else if (x < 140) v = 0;                /* back porch */
        else v = 20 + (int)(50.0 * sin((i + variant * 17) * 0.0007)) + ((i * 7 + variant) % 9);
        b[i] = (int8_t)v;
    }
}

static int load_dump(const char *path, u8 *f)
{   /* real recording: s16 I,Q pairs (8 B/pair; first two s16 used) -> int8 atan2*64/pi*... */
    int fd = open(path, O_RDONLY); if (fd < 0) return -1;
    static u8 raw[921664]; long n = read(fd, raw, sizeof raw); close(fd);
    if (n < 8 * (WIN_N + 1)) return -1;
    u32 *info = (u32 *)f; info[0] = 2000; info[1] = 2000; info[2] = 0; info[3] = WIN_N;
    int8_t *b = (int8_t *)(f + 16); const short *p = (const short *)raw;
    double pi = 0, pq = 0;
    for (int i = 0; i < WIN_N; i++) {
        double I = p[i * 4], Q = p[i * 4 + 1];
        double re = I * pi + Q * pq, im = Q * pi - I * pq;
        b[i] = (int8_t)(atan2(im, re) * 64.0 / 3.14159265);
        pi = I; pq = Q;
    }
    return 0;
}

static void *poller(void *a)
{
    (void)a; u32 last = 0;
    while (!g_stop) {
        int fd = open(PATH_CANVAS_BIN, O_RDONLY);
        if (fd >= 0) {
            u8 h[16]; if (read(fd, h, 16) == 16) {
                u32 seq; seq = *(u32 *)(h + 12);
                g_poll_n++;
                if (seq < last) g_poll_back++;
                if (seq > last) last = seq;
                if (seq > g_poll_max) g_poll_max = seq;
            }
            close(fd);
        }
        usleep(300);
    }
    return 0;
}

struct runres { double wall_per_win_ms, job_ms, dem_ms; int overlap2, overlap_pairs, order_bad, seq_bad, frames_bad, windows; u32 first_seq; };

static void reset_state(void)
{
    g_inn = 0; g_pub = g_tk_next; g_raw_infl = 0; g_seed = ~1u; g_carry.valid = 0; g_wr = 0; g_pend = 0;
    g_acc[5] = g_acc[6] = 0; for (int di = 0; di < MAXW; di++) g_dinit[di] = 0;
}

static struct runres run(u32 nw, int windows, u32 cap_us, int real)
{
    struct runres rr; memset(&rr, 0, sizeof rr);
    set_workers(nw); reset_state();
    u32 tk0 = g_tk_next; u32 fr0 = frames;
    u64 t0 = now_us();
    for (int k = 0; k < windows; k++) {
        int dispatched = 0;
        if (g_pend) { g_pend = 0; pipe_dispatch(); dispatched = 1; }
        u8 *cb = g_bufs[g_wr];
        { u64 e = now_us() + cap_us; while (now_us() < e) usleep(200); }   /* sync USB read of window k */
        memcpy(cb, g_frame[real ? (k & 1) : (k & 1)], sizeof g_frame[0]);
        g_pj.buf = cb; g_pj.len = sizeof g_frame[0]; g_pj.status = 0; g_pj.ant = 1; g_pj.freq = 5806; g_pj.band = 4; g_pj.ch = 5;
        g_pj.in_holdover = 1; g_pj.radio = 1;
        g_pend = 1; g_wr = (g_wr + 1u) % NBUF;
        while (g_inn > (dispatched ? (int)g_nw - 1 : 0)) collect_oldest();
        struct wres res; carry_take(&res);
    }
    if (g_pend) { g_pend = 0; pipe_dispatch(); }
    quiesce_all();
    u64 t1 = now_us();
    rr.windows = windows;
    rr.wall_per_win_ms = (double)(t1 - t0) / windows / 1000.0;
    rr.job_ms = (double)g_acc[5] / windows / 1000.0; rr.dem_ms = (double)g_acc[6] / windows / 1000.0;
    /* checks from the per-ticket log */
    u32 lastseq = 0; u64 last_pub = 0;
    for (int k = 0; k < windows; k++) {
        struct host_log *l = &g_host_log[(tk0 + k - 1u) % HOST_LOG_N];
        if (l->tk != tk0 + k) { rr.order_bad++; continue; }
        if (l->t_pub < last_pub) rr.order_bad++;       /* publish times must follow ticket order */
        last_pub = l->t_pub;
        if (k == 0) rr.first_seq = l->seq;
        if (l->seq <= lastseq && k) rr.seq_bad++;
        if (k && l->seq != lastseq + 1u) rr.frames_bad++;
        lastseq = l->seq;
        if (k) {   /* overlap of job k with job k-1: start of k before end(demod) of k-1 */
            struct host_log *p = &g_host_log[(tk0 + k - 2u) % HOST_LOG_N];
            if (l->t0 < p->t_pub) rr.overlap_pairs++;
        }
        if (k > 1) {   /* job k starts before job k-2 published: needs 3 threads */
            struct host_log *p2 = &g_host_log[(tk0 + k - 3u) % HOST_LOG_N];
            if (l->t0 < p2->t_pub) rr.overlap2++;
        }
    }
    (void)fr0;
    return rr;
}


/* ---- fix25 unit tests: gate-scan analysis and phase tracker against a modelled gated radio ---- */
static u32 lcg_s = 12345; static u32 lcg(void) { lcg_s = lcg_s * 1664525u + 1013904223u; return lcg_s >> 8; }
static int test_gs(void)
{
    static u64 t[GS_MAX]; static u32 r[GS_MAX]; u32 n = 0; u64 T0 = 5000000, P = 107300, A = 51200;
    for (u64 tt = 0; tt < 1000000 && n < GS_MAX; tt += 1200 + lcg() % 200, n++) {
        t[n] = T0 + tt; u64 ph = (tt + 33000) % P;
        r[n] = ph < A ? 4000 + lcg() % 500 : 30 + lcg() % 40;
    }
    static struct gs_res g; gs_analyze(t, r, n, &g);
    printf("gs_analyze: n=%u ok=%u thr=%u rises=%u falls=%u period=%llu (true %llu) active=%llu (true %llu) off=%llu min/max period %llu/%llu\n",
           n, g.ok, g.thr, g.nrise, g.nfall, (unsigned long long)g.period_us, (unsigned long long)P, (unsigned long long)g.active_us, (unsigned long long)A,
           (unsigned long long)g.off_us, (unsigned long long)g.per_min, (unsigned long long)g.per_max);
    int bad = !g.ok || g.period_us < P - 1500 || g.period_us > P + 1500 || g.active_us < A - 2500 || g.active_us > A + 2500;
    for (u32 i = 0; i < n; i++) r[i] = 4000;   /* continuous RX: must report no cycle */
    gs_analyze(t, r, n, &g); if (g.ok) { printf("gs_analyze: FALSE cycle on continuous signal\n"); bad = 1; }
    return bad;
}
/* radio model: true cycle Pt, active At, edge at e0 + k*Pt. hook gate finds the open gate 0..10 ms late. */
static int test_phase(u64 Pt, u32 sync_n, u32 use_scan)
{
    struct phase_st p = g_ph; p.on = 1; p.sync_n = sync_n; p.P = 110000; p.valid = 0; p.L = 3000; p.since = 0; p.force = 0; p.best_len = 0;
    u64 At = 51000, e0 = 1000000, now = 2000000, cap = 16000; u32 full = 0, part = 0, ng = 0, nsy = 0; u64 first = now, waited = 0;
    if (use_scan) { p.P = (u32)Pt; p.E = e0 + 7 * Pt; p.valid = 1; }
    int k_ok = 1;
    for (int w = 0; w < 400; w++) {
        int gated = ph_next_gated(&p); u64 tsend = now, cstart;
        if (!gated) { u64 at = ph_send_at(&p, now); if (at > now) { waited += at - now; now = at; } tsend = now; cstart = tsend + 3500; }
        else {   /* hook: wait for open gate (late 0..10 ms) */
            u64 c = tsend + 2000, ph = (c - e0) % Pt; u64 ec = c - ph;                 /* last edge */
            cstart = ph < At - cap ? c : ec + Pt + (lcg() % 10000); if (ph < At - cap) cstart = c + (lcg() % 3000); }
        u64 ph = (cstart - e0) % Pt; u32 rl = (ph + cap + 1000 <= At) ? 100000 : 50000;   /* edge-cut window = shorter reply */
        u64 thdr = cstart + cap + 1000 + 500;
        ph_after_reply(&p, gated, rl, tsend, thdr, (u32)cap);
        if (rl == 100000) full++; else part++;
        if (gated) nsy++; else ng++;
        now = thdr + 45000;   /* payload / demod / join */
    }
    printf("phase model Pt=%llu sync_n=%u scan=%u: full=%u partial=%u gated=%u ungated=%u wall/window=%.1f ms  est P=%u L=%u waited/window=%.1f ms\n",
           (unsigned long long)Pt, sync_n, use_scan, full, part, nsy, ng, (double)(now - first) / 400000.0, p.P, p.L, (double)waited / 400000.0);
    (void)k_ok; return full < 360;
}


/* ---- fix25 wintime tests ---- */
extern double fabs(double);
extern int rand(void);
extern void *fopen(const char *, const char *);
extern char *fgets(char *, int, void *);
extern int fclose(void *);
extern int rename(const char *, const char *);
static int wt_cnt_lines(const char *path)
{
    void *f = fopen(path, "r"); if (!f) return -1;
    static char b[2048]; int n = 0; while (fgets(b, sizeof b, f)) n++; fclose(f); return n;
}
static u32 g_rnd = 12345u;
static u32 rndu(u32 m) { g_rnd = g_rnd * 1664525u + 1013904223u; return (g_rnd >> 8) % m; }
/* synthetic radio: cycle P us, dead (empty) third at the end: [P-dead, P). 16 ms capture, empty reply short, picture reply +45 ms */
static int test_wt(u32 Ptrue, u32 dead, int cycles, int gs)
{
    g_wt_on = 1; g_wt_seq = 0; g_wt_flushed = 0; g_wt_en = 0; g_wt_fitP = 0; g_wt_prev_cls = 9u; g_wt_dead_n = 0; g_wt_gsvalid = 0;
    g_wt_fl_open = 0; g_wt_csv_size = 0;
    sys_unlink(ODJI_DIR "/wintime.csv"); sys_unlink(ODJI_DIR "/wintime.prev.csv"); sys_unlink(ODJI_DIR "/wintime.1.csv");
    static u8 buf[16 + 64]; u32 *info = (u32 *)buf;
    u64 t = 1000000ULL, t0 = t; u32 nrows = 0, ne = 0, np = 0;
    u64 P0 = t0 + 300000;   /* a rise edge near the start (gate-scan style E) */
    if (gs) wt_set_gs(Ptrue, P0, 1);
    while (t < t0 + (u64)cycles * Ptrue) {
        u32 ph = (u32)((t - P0 + 100u * Ptrue) % Ptrue);   /* phase of capture start */
        int empty = ph >= Ptrue - dead;
        struct wt_rcv r; memset(&r, 0, sizeof r);
        u64 hdr = t + 16000 + 1000 + (empty ? 400 : 45000 + (u64)rndu(2000));
        r.req0 = t - 2000; r.req1 = r.req0 + 90; r.rx0 = t + 100; r.hdr = hdr; r.end = hdr + (empty ? 0 : 3200);
        r.ncall = empty ? 1 : 3; r.d[0] = (u32)(hdr - r.rx0); r.d[1] = 1100; r.d[2] = 900; r.len = empty ? 32 : 115200; r.cmd = CMD_FM_DEMOD; r.ok = 1;
        u32 seq = wt_commit(&r, 1, 1, 0, 1, 16000);
        info[2] = 0; info[3] = empty ? 0 : 100000;
        wt_fill(seq, buf, 16 + 64, 1, empty ? 0 : 230, 400, empty ? 0 : 1, 0, empty ? 0 : 30000);
        nrows++; if (empty) ne++; else np++;
        t = hdr + (empty ? 800 : 5000);
        if (nrows % 500 == 0) wt_flush(0);
    }
    u32 w1 = wt_flush(1);
    int lines = wt_cnt_lines(ODJI_DIR "/wintime.csv");
    char tb[1536]; char *e = wt_summary(tb, t); (void)e;
    double errP = fabs((double)g_wt_fitP - (double)Ptrue);
    int bad = 0;
    printf("wintime test P=%u dead=%u cycles=%d gs=%d: rows=%u (empty %u pic %u) flushed_last=%u csv_lines=%d (expect rows+1) fit_P=%u err=%.1f us edges=%u dead_len_ema=%u\n", Ptrue, dead, cycles, gs, nrows, ne, np, w1, lines, g_wt_fitP, errP, g_wt_en, g_wt_dead_len);
    if (lines != (int)nrows + 1) bad |= 1;
    if (!gs && errP > 100.0) bad |= 2;
    if (!gs && (g_wt_dead_len < dead - 50000 || g_wt_dead_len > dead + 50000)) bad |= 4;
    /* phase column of the last rows is between 0 and P */
    for (u32 s = g_wt_seq - 20; s <= g_wt_seq; s++) { const struct wt_row *w = &g_wt[s % WT_N]; if (w->seq == s && w->p_used && w->phase_us >= w->p_used) bad |= 8; if (w->seq == s && !w->filled) bad |= 16; }
    return bad;
}
static int test_wt_misc(void)
{
    int bad = 0;
    /* off = zero effect: nothing committed */
    g_wt_on = 0; u32 before = g_wt_seq; struct wt_rcv r; memset(&r, 0, sizeof r);
    wt_commit(&r, 0, 1, 0, 0, 16000); wt_fill(5, 0, 0, 1, 0, 0, 0, 0, 0);
    if (g_wt_seq != before || g_wt_cur_seq != 0) bad |= 1;
    g_wt_on = 1;
    /* rotation: > 2 MB of rows -> wintime.1.csv exists and wintime.csv small */
    g_wt_seq = 0; g_wt_flushed = 0; g_wt_fl_open = 0; g_wt_csv_size = 0;
    sys_unlink(ODJI_DIR "/wintime.csv"); sys_unlink(ODJI_DIR "/wintime.1.csv");
    for (int i = 0; i < 30000; i++) { r.req0 = 1000ULL * i; r.hdr = r.req0 + 20000; r.end = r.hdr + 100; r.ok = 1; r.cmd = CMD_FM_DEMOD; wt_commit(&r, 1, 1, 0, 1, 16000); if (i % 1000 == 999) wt_flush(0); }
    wt_flush(1);
    int l0 = wt_cnt_lines(ODJI_DIR "/wintime.csv"), l1 = wt_cnt_lines(ODJI_DIR "/wintime.1.csv");
    printf("rotation: wintime.csv lines=%d wintime.1.csv lines=%d csv_size=%u\n", l0, l1, g_wt_csv_size);
    if (l1 < 1000 || l0 < 2 || l0 > 16500) bad |= 2;
    return bad;
}
static void wt_overhead(void)
{
    struct wt_rcv r; memset(&r, 0, sizeof r); static u8 buf[80]; r.ok = 1; r.cmd = CMD_FM_DEMOD; r.ncall = 3;
    g_wt_on = 1; g_wt_en = 0; g_wt_prev_cls = 9u;
    int N = 200000; u64 a = now_us();
    for (int i = 0; i < N; i++) {
        r.req0 = 1000ULL * i * 50; r.hdr = r.req0 + 20000; r.end = r.hdr + 100;
        u32 seq = wt_commit(&r, 1, 1, 0, 1, 16000);
        ((u32 *)buf)[3] = (i % 10 < 3) ? 0 : 100000;
        wt_fill(seq, buf, 80, 1, 200, 300, 1, 0, 1000);
        if (i % 1000 == 999) wt_flush(0);
    }
    u64 b = now_us();
    double us = (double)(b - a) / N;
    u64 c = now_us(); for (int i = 0; i < 100000; i++) (void)now_us(); u64 d = now_us();
    double clk = (double)(d - c) / 100000.0;
    printf("OVERHEAD host: commit+fill+amortised flush = %.3f us/window; clock call = %.3f us; extra clock calls per window ~%d. Window period ~50000 us => host %.4f %%. Device (A53 ~3-5x slower, clock = syscall ~1-2 us): ~%.3f %%\n",
           us, clk, 4, (us + 4 * clk) / 50000.0 * 100.0, (us * 5 + 4 * 2.0) / 50000.0 * 100.0);
}

/* ===== fix25 AUTO4 host tests (2026-12-08): drive the real path wt_commit -> wt_fill -> a4_feed ===== */
extern long strtol(const char *, char **, int);
static u32 a4t_gain_ok = 1, a4t_b3 = 0x0au;
/* one window: request mask from daemon_amask (as main loop), class cls (0 empty, 1 weak, 2 picture), slot word from the "hook" */
static u32 a4t_win(u32 cur_ant, u32 cls_for_mask(u32 m, u32 i), u32 i, u32 *used_out)
{
    static u8 buf[16 + 64]; u32 *info = (u32 *)buf; memset(buf, 0, sizeof buf);
    u32 m = daemon_amask(cur_ant, g_a4.k);
    g_wt_amask = m;
    struct wt_rcv r; memset(&r, 0, sizeof r);
    r.req0 = 1000 + i * 16000ULL; r.req1 = r.req0 + 90; r.rx0 = r.req0 + 100; r.hdr = r.req0 + 17000; r.end = r.hdr + 3200;
    r.ncall = 3; r.len = 115200; r.cmd = CMD_FM_DEMOD; r.ok = 1; r.gain_ok = a4t_gain_ok; r.gain = a4t_b3 << 24 | 0x1234u;
    u32 seq = wt_commit(&r, 0, 1, 0, 0, 16000);
    g_a4.k++;
    u32 cls = cls_for_mask(m, i);
    info[0] = 111; info[1] = 222; info[2] = (i & 1u) | (m << 8) | (1u << 16) | (m << 24); info[3] = cls ? 5000u : 0u;
    wt_fill(seq, buf, cls ? 115200u : 16u, 1, cls == 2u ? 250u : cls == 1u ? 20u : 0u, 100, cls == 2u, 0, 100);
    if (used_out) *used_out = m;
    return cls;
}
static void a4t_reset(void)   /* old tests: 2 candidates 0x0c,0x03 (generic), new tests call a4t_reset5 */
{
    g_wt_on = 1; g_wt_seq = 0; g_amask_ovr = 0; g_a4_on = 1;
    g_a4.nc = 2u; g_a4.cand[0] = 0x0cu; g_a4.cand[1] = 0x03u; g_a4.cand[2] = g_a4.cand[3] = 0u; g_a4.k = 0u; a4_reset();
    g_a4.scored = g_a4.dead = g_a4.foreign = 0u; a4t_gain_ok = 1; a4t_b3 = 0x0au;
}
static void a4t_reset5(void)
{
    a4t_reset(); static const u32 d[5] = { 0x04u, 0x08u, 0x01u, 0x02u, 0x0cu };
    g_a4.nc = 5u; for (u32 i = 0; i < 5u; i++) g_a4.cand[i] = d[i]; a4_reset();
}
static u32 a4t_rate[16], a4t_die_mask = 0, a4t_die_at = 0;   /* picture rate % per mask; mask a4t_die_mask has rate 0 from window a4t_die_at */
static u32 q_tab(u32 m, u32 i) { u32 r = (m == a4t_die_mask && i >= a4t_die_at) ? 0u : a4t_rate[m & 15u]; return ((i * 37u) % 100u) < r ? 2u : 0u; }
static u32 a4t_bad_after = 0xffffffffu, a4t_dead_from = 0, a4t_dead_to = 0;
static u32 q_both_good(u32 m, u32 i) { (void)m; (void)i; return 2u; }
static u32 q_0c_dies(u32 m, u32 i) { return (m == 0x0cu && i >= a4t_bad_after) ? 0u : 2u; }
static u32 q_0c_dead(u32 m, u32 i) { (void)m; return (i >= a4t_dead_from && i < a4t_dead_to) ? 0u : 2u; }
static u32 q_0c_always_empty(u32 m, u32 i) { (void)i; return m == 0x0cu ? 0u : 2u; }
static u32 q_0c_flaky(u32 m, u32 i) { return m == 0x0cu ? ((i & 1u) ? 2u : 1u) : 2u; }
static u32 q_all_empty(u32 m, u32 i) { (void)m; (void)i; return 0u; }
static int test_a4(void)
{
    int bad = 0, b;
    /* (1) set-amask pass-through: parsed like the command, reaches request AND presend (daemon_amask) unchanged for any k */
    { static const char *const ms[6] = { "0x01", "0x02", "0x04", "0x08", "0x03", "0x0c" }; b = 0;
      for (int t = 0; t < 6; t++) {
        a4t_reset(); const char *mp = peek_skip(ms[t]); u32 mv = 0;
        if (!(peek_hex(&mp, &mv) == 0 && mv <= 0x0fu)) { b = 1; break; }
        g_amask_ovr = mv; u32 want = (u32)strtol(ms[t], 0, 16);
        for (u32 ca = 0; ca < 3u; ca++) for (u32 k = 0; k < 64u; k++) if (daemon_amask(ca, k) != want) b = 1;
        g_a4_on = (0u != 1u && 0u != 2u && !g_amask_ovr) ? 1u : 0u; if (g_a4_on) b = 1;   /* same formula as main loop */
        u32 nsw0 = g_a4.nsw, sc0 = g_a4.scored;
        for (u32 i = 0; i < 40u; i++) { u32 u; a4t_win(0, q_all_empty, i, &u); if (u != want) b = 1; }
        if (g_a4.nsw != nsw0 || g_a4.scored != sc0) b = 1;   /* override: AUTO4 stays out */
      }
      { const char *mp = "0x10"; u32 mv = 0; if (peek_hex(&mp, &mv) == 0 && mv <= 0x0fu) b = 1; }   /* refused */
      printf("a4 test 1 fixed mask pass-through (01 02 04 08 03 0c): %s\n", b ? "FAIL" : "PASS"); bad |= b << 0; }
    /* (2) slot read-back fields land in the wintime row */
    { a4t_reset(); b = 0; g_amask_ovr = 0x0cu; g_a4_on = 0;
      a4t_win(0, q_both_good, 1, 0);   /* i=1 -> slot 1 */
      const struct wt_row *w = &g_wt[g_wt_seq % WT_N]; static char txt[1024]; wt_row_txt(txt, w);
      u32 col[64]; int nc = 0; const char *s = txt; while (*s && nc < 64) { col[nc++] = (u32)strtol(s, (char **)&s, 10); if (*s == ',') s++; else break; }
      /* tail (fix29: 6 extra columns appended): amask,a4_act,slotw,rb_mask,rb_en,used_mask,slot,rms0,rms1,hold,pick,clk0,clk1,bad0,bad1 */
      if (nc < 15) b = 1; else { u32 *t = &col[nc - 15];
        if (t[9] || t[10] || t[11] || t[12] || t[13] || t[14]) b = 1;   /* info2 bits 1-5 and info clicks all 0 here */
        if (t[0] != 0x0cu || t[1] != 0u || t[2] != (1u | 0x0cu << 8 | 1u << 16 | 0x0cu << 24) || t[3] != 0x0cu || t[4] != 1u || t[5] != 0x0cu || t[6] != 1u || t[7] != 111u || t[8] != 222u) b = 1;
        printf("  row tail: amask=%u a4_act=%u slotw=%u rb_mask=%u rb_en=%u used_mask=%u slot=%u rms0=%u rms1=%u\n", t[0], t[1], t[2], t[3], t[4], t[5], t[6], t[7], t[8]); }
      int hn = 0; for (const char *h = WT_HDR; *h; h++) if (*h == ',') hn++;
      if (hn + 1 != nc) { b = 1; printf("  header cols %d != row cols %d\n", hn + 1, nc); }
      printf("a4 test 2 read-back rb_en/rb_mask in wintime row: %s\n", b ? "FAIL" : "PASS"); bad |= b << 1; }
    /* (3) gain phase known: active pair dies -> switch within A4_DROP_N missed windows */
    { a4t_reset(); b = 0; a4t_bad_after = 100; u32 nsw0 = g_a4.nsw, miss = 0, sw_at = 0;
      for (u32 i = 0; i < 200u && !sw_at; i++) { u32 u; u32 c = a4t_win(0, q_0c_dies, i, &u); if (u == 0x0cu && c != 2u) miss++; if (g_a4.nsw != nsw0) sw_at = i; }
      if (!sw_at || miss > A4_DROP_N || g_a4.cand[g_a4.act] != 0x03u || g_a4.why != 1u || g_a4.nsw - nsw0 != 1u) b = 1;
      printf("  switched at window %u after %u missed windows on 0x0c, now 0x%02x why=%s\n", sw_at, miss, g_a4.cand[g_a4.act], A4_WHY[g_a4.why & 3u]);
      u32 nsw1 = g_a4.nsw; for (u32 i = 200; i < 400u; i++) a4t_win(0, q_0c_dies, i, 0);   /* stays on the good pair */
      if (g_a4.nsw != nsw1 || g_a4.cand[g_a4.act] != 0x03u) b = 1;
      printf("a4 test 3 known phase: switch within A4_DROP_N missed windows: %s\n", b ? "FAIL" : "PASS"); bad |= b << 2; }
    /* (4) dead phase 0xec windows are not scored: 20 cycles of 31 windows, 10 dead (empty, b3 0xec) + 21 live pictures */
    { a4t_reset(); b = 0; u32 nsw0 = g_a4.nsw, nd = 0;
      for (u32 i = 0; i < 620u; i++) { u32 ph = i % 31u; a4t_b3 = ph < 10u ? 0xecu : (ph < 20u ? 0x0au : 0x2bu); a4t_dead_from = i - ph; a4t_dead_to = i - ph + 10u; a4t_win(0, q_0c_dead, i, 0); if (ph < 10u) nd++; }
      a4t_b3 = 0xecu; a4t_dead_from = 620; a4t_dead_to = 700; for (u32 i = 620; i < 660u; i++) { a4t_win(0, q_0c_dead, i, 0); nd++; }   /* 40 dead in a row */
      if (g_a4.nsw != nsw0 || g_a4.dead != nd || g_a4.cand[g_a4.act] != 0x0cu) b = 1;
      printf("  dead windows %u (not scored %u), scored %u, switches %u\n", nd, g_a4.dead, g_a4.scored, g_a4.nsw - nsw0);
      printf("a4 test 4 dead phase 0xec not scored: %s\n", b ? "FAIL" : "PASS"); bad |= b << 3; }
    /* (5) phase unknown (gain_ok 0): only 24 empty active windows in a row switch; 23 then a picture does not */
    { a4t_reset(); b = 0; a4t_gain_ok = 0; u32 nsw0 = g_a4.nsw, run = 0, sw_run = 0;
      for (u32 i = 0; i < A4_EMPTY_N - 1u; i++) a4t_win(0, q_0c_always_empty, i, 0);
      if (g_a4.nsw != nsw0) b = 1;
      a4t_win(0, q_both_good, A4_EMPTY_N - 1u, 0);   /* picture on 0x0c resets the run */
      for (u32 i = A4_EMPTY_N; i < 400u && g_a4.nsw == nsw0; i++) { u32 u; a4t_win(0, q_0c_always_empty, i, &u); if (u == 0x0cu) run++; if (g_a4.nsw != nsw0) sw_run = run; }
      if (g_a4.nsw - nsw0 != 1u || sw_run != A4_EMPTY_N || g_a4.why != 3u || g_a4.cand[g_a4.act] != 0x03u) b = 1;
      printf("  switched after %u empty active windows in a row, why=%s\n", sw_run, A4_WHY[g_a4.why & 3u]);
      printf("a4 test 5 unknown phase: only %u misses in a row switch: %s\n", A4_EMPTY_N, b ? "FAIL" : "PASS"); bad |= b << 4; }
    /* (6) every 16th window probes the other pair and returns; equal pairs never switch; better probe switches (hysteresis) */
    { a4t_reset(); b = 0; u32 nsw0 = g_a4.nsw, np = 0, prev = 0;
      for (u32 i = 0; i < 1600u; i++) { u32 u; a4t_win(0, q_both_good, i, &u);
        int probe = (i % A4_PROBE_EVERY) == A4_PROBE_EVERY - 1u; if ((u == 0x03u) != probe) b = 1; if (u == 0x03u) np++;
        if (prev == 0x03u && u != 0x0cu) b = 1; prev = u; }
      if (np != 50u || g_a4.nsw != nsw0) b = 1;
      printf("  probes %u of 1600 (1/32 = 50), equal pairs switches %u\n", np, g_a4.nsw - nsw0);
      a4t_reset(); nsw0 = g_a4.nsw; u32 sw_at = 0;
      for (u32 i = 0; i < 400u && !sw_at; i++) { a4t_win(0, q_0c_flaky, i, 0); if (g_a4.nsw != nsw0) sw_at = i; }
      if (!sw_at || g_a4.why != 2u || g_a4.cand[g_a4.act] != 0x03u) b = 1;
      printf("  flaky 0x0c (ewma %d) vs 0x03 (ewma %d): switch at window %u why=%s\n", g_a4.ew[0], g_a4.ew[1], sw_at, A4_WHY[g_a4.why & 3u]);
      printf("a4 test 6 probe every 32nd window and return: %s\n", b ? "FAIL" : "PASS"); bad |= b << 5; }
    /* fix29 tests: 5 default candidates (singles + 0x0c; 0x03 is NOT a candidate: zero pictures live) */
    { a4t_reset(); a4t_reset5(); b = 0; u32 want[5] = { 0x04u, 0x08u, 0x01u, 0x02u, 0x0cu };
      static struct a4_state fresh = { 5u, { 0x04u, 0x08u, 0x01u, 0x02u, 0x0cu }, 0u, 0u, {0}, {0}, {0}, 0u, 0u, 0u, 0u, 0u, 0u, 0ULL, 0u, 0u, 0u };
      for (u32 i = 0; i < 5u; i++) if (fresh.cand[i] != want[i] || g_a4.cand[i] != want[i]) b = 1;
      if (fresh.nc != 5u || g_a4.act != 0u || daemon_amask(0, 0) != 0x04u) b = 1;
      for (u32 i = 0; i < 5u; i++) if (fresh.cand[i] == 0x03u) b = 1;
      printf("a4 test 7 default candidates 04 08 01 02 0c, start 0x04: %s\n", b ? "FAIL" : "PASS"); bad |= b << 6; }
    /* (8) best = 0x04 (60 %), others lower, 0x01 zero: stays on 0x04 for 4000 windows, 0 switches, probe cost <= 1/32, never leaves for zero mask */
    { a4t_reset5(); b = 0; for (u32 m = 0; m < 16u; m++) a4t_rate[m] = 0; a4t_rate[4] = 60; a4t_rate[8] = 50; a4t_rate[2] = 30; a4t_rate[12] = 55; a4t_rate[1] = 0;
      a4t_die_mask = 0; u32 nsw0 = g_a4.nsw, np = 0, on_zero = 0;
      for (u32 i = 0; i < 4000u; i++) { u32 u; a4t_win(0, q_tab, i, &u); if (u != g_a4.cand[g_a4.act]) np++; if (g_a4.cand[g_a4.act] == 0x01u) on_zero++; }
      printf("  probes %u of 4000 (cap 1/32 = 125), switches %u, windows on zero mask %u, banned(0x01)=%d\n", np, g_a4.nsw - nsw0, on_zero, a4_banned(2));
      if (g_a4.nsw != nsw0 || np > 125u || on_zero || !a4_banned(2) || g_a4.cand[g_a4.act] != 0x04u) b = 1;
      printf("a4 test 8 stays on best, small probe cost, zero mask banned: %s\n", b ? "FAIL" : "PASS"); bad |= b << 7; }
    /* (9) active 0x04 dies: goes to the best live other (0x08 > 0x02), never to the zero-picture 0x01 */
    { a4t_reset5(); b = 0; for (u32 m = 0; m < 16u; m++) a4t_rate[m] = 0; a4t_rate[4] = 60; a4t_rate[8] = 55; a4t_rate[2] = 30; a4t_rate[12] = 40; a4t_rate[1] = 0;
      a4t_die_mask = 0x04u; a4t_die_at = 1500; u32 nsw0 = g_a4.nsw, sw_at = 0, on_zero = 0;
      for (u32 i = 0; i < 3000u; i++) { a4t_win(0, q_tab, i, 0); if (!sw_at && g_a4.nsw != nsw0 && i >= 1500u) sw_at = i; if (g_a4.cand[g_a4.act] == 0x01u) on_zero++; }
      printf("  0x04 died at 1500, switched at %u to 0x%02x why=%s, windows on zero mask %u, total switches %u\n", sw_at, g_a4.cand[g_a4.act], A4_WHY[g_a4.why & 3u], on_zero, g_a4.nsw - nsw0);
      if (!sw_at || sw_at > 1500u + 60u || g_a4.cand[g_a4.act] != 0x08u || on_zero) b = 1;
      printf("a4 test 9 drop goes to best live candidate, not to a zero-picture one: %s\n", b ? "FAIL" : "PASS"); bad |= b << 8; }
    /* (10) active 0x04 is clearly worse (20 %) than 0x08 (70 %): probes find it and switch once */
    { a4t_reset5(); b = 0; for (u32 m = 0; m < 16u; m++) a4t_rate[m] = 0; a4t_rate[4] = 20; a4t_rate[8] = 70; a4t_rate[2] = 20; a4t_rate[12] = 20; a4t_rate[1] = 20;
      a4t_die_mask = 0; u32 nsw0 = g_a4.nsw, sw_at = 0;
      for (u32 i = 0; i < 3000u; i++) { a4t_win(0, q_tab, i, 0); if (!sw_at && g_a4.nsw != nsw0) sw_at = i; }
      printf("  first switch at window %u, now 0x%02x, switches %u\n", sw_at, g_a4.cand[g_a4.act], g_a4.nsw - nsw0);
      if (!sw_at || g_a4.cand[g_a4.act] != 0x08u) b = 1;
      printf("a4 test 10 probe finds a clearly better antenna: %s\n", b ? "FAIL" : "PASS"); bad |= b << 9; }
    /* (11) all candidates dead: no endless switching storm onto banned masks */
    { a4t_reset5(); b = 0; for (u32 m = 0; m < 16u; m++) a4t_rate[m] = 0; a4t_die_mask = 0; u32 nsw0 = g_a4.nsw;
      for (u32 i = 0; i < 3000u; i++) a4t_win(0, q_tab, i, 0);
      printf("  all dead: switches %u in 3000 windows\n", g_a4.nsw - nsw0);
      if (g_a4.nsw - nsw0 > 8u) b = 1;
      printf("a4 test 11 all candidates dead, no switch storm: %s\n", b ? "FAIL" : "PASS"); bad |= b << 10; }
    g_amask_ovr = 0; a4t_reset(); g_wt_on = 0;
    return bad;
}

int main(int argc, char **argv)
{
    int windows = argc > 1 ? atoi(argv[1]) : 240;
    g_host_spin_us = argc > 2 ? (u32)atoi(argv[2]) : 25000;
    u32 cap_us = argc > 3 ? (u32)atoi(argv[3]) : 20000;
    int real = 0; int ubad = test_gs(); ubad += test_phase(103000, 10, 0); ubad += test_phase(110000, 10, 1); ubad += test_phase(98000, 6, 0); printf("fix25 unit tests: %s\n", ubad ? "FAIL" : "PASS");
    mkdir(ODJI_DIR, 0777);
    { /* fix31 routing: single masks -> EXACTLY fix30's words (cmd 18, fm_a2) in every state; pairs -> cmd 20 with
       * skip | m7<<24 | pick<<26; after pf_fall_back / set-pf off / set-m7 off pairs -> fix30's cmd 16 words exactly */
      int bad = 0; int sm = g_m7; u32 spm = g_pick_mode; int spf = g_pf;
      u32 ms[4] = { 0x04u, 0x08u, 0x0cu, 0x03u };
      for (int st = 0; st < 5; st++) {       /* 0 pf on m7 2, 1 pf on m7 1 pick 0, 2 pf off, 3 m7 off, 4 after pf_fall_back */
        g_m7 = st == 1 ? 1 : (st == 3 ? -1 : 2); g_pick_mode = st == 1 ? 0u : 1u; g_pf = st == 2 ? 0 : 1; g_pf_fb = 0;
        if (st == 4) pf_fall_back("hosttest");
        for (int i = 0; i < 4; i++) { u32 m = ms[i]; int pair = (m & (m - 1u)) != 0u;
          u32 f30c = pair ? CMD_FM_DEMOD : (g_m7 >= 0 ? CMD_FM_DEMOD_FAST : CMD_FM_DEMOD);          /* fix30 words */
          u32 f30a = pair ? (123u | (g_pick_mode << 24)) : (g_m7 >= 0 ? (123u | ((u32)g_m7 << 24)) : 123u);
          int fast = pair && st <= 1;
          u32 ec = fast ? CMD_FM_DEMOD_PAIR_FAST : f30c;
          u32 ea = fast ? (123u | ((u32)g_m7 << 24) | (g_pick_mode << 26)) : f30a;
          if (req_cmd(m) != ec || req_a2(m, 123u) != ea || (fast && (req_a2(m, 0xffffffffu) >> 28) != 0u)) { bad++;
            printf("fix31 routing FAIL state %d mask 0x%02x cmd %u a2 0x%08x\n", st, m, req_cmd(m), req_a2(m, 123u)); } } }
      g_m7 = sm; g_pick_mode = spm; g_pf = spf; g_pf_fb = 0; g_pf_fb_why = "";
      printf("fix31 routing tests: %s\n", bad ? "FAIL" : "PASS"); if (bad) return 5; }
    { /* fix31 cmd-20 trailer strip: good reply -> len - 20 + stats; short / bad magic -> refused with the reason */
      int bad = 0; u8 pl[64]; for (int i = 0; i < 64; i++) pl[i] = (u8)i;
      u32 tr[5] = { PF_TRAILER_MAGIC, 2u | (1u << 8), 1000u, 2000u, 300u }; memcpy(pl + 44, tr, 20);
      u32 l = 64u, n0 = g_pf_n; if (pf_strip_trailer(&l, pl) != 0 || l != 44u || g_pf_n != n0 + 1u || g_pf_mode_used != 0x102u) bad++;
      l = 20u; g_pf_bad_why = 0; if (pf_strip_trailer(&l, pl) == 0 || !g_pf_bad_why || g_pf_bad_why[0] != 's') bad++;
      pl[44] ^= 1u; l = 64u; if (pf_strip_trailer(&l, pl) == 0 || g_pf_bad_why[0] != 'm') bad++;
      g_pf_bad_why = 0; g_pf_n = n0;
      printf("fix31 cmd20 trailer tests: %s\n", bad ? "FAIL" : "PASS"); if (bad) return 6; }
    { int ab = test_a4(); printf("fix30 AUTO4 tests: %s (mask %d)\n", ab ? "FAIL" : "PASS", ab); if (ab) return 4; }
    { int wb = test_wt(507123, 169000, 80, 0); rename(ODJI_DIR "/wintime.csv", ODJI_DIR "/sample_t1.csv"); wb |= test_wt(507000, 169000, 40, 1); wb |= test_wt(10130 * 50, 150000, 80, 0); wb |= test_wt_misc(); printf("fix25 wintime tests: %s (mask %d)\n", wb ? "FAIL" : "PASS", wb); if (wb) return 3; wt_overhead(); }
    sys_unlink(PATH_CANVAS_BIN);   /* stale file from an earlier run would look like seq going backwards */
    if (argc > 4 && load_dump(argv[4], g_frame[0]) == 0 && load_dump(argv[4], g_frame[1]) == 0) real = 1;
    if (!real) { make_synth(g_frame[0], 0); make_synth(g_frame[1], 1); }
    diversity_reset(&div);
    worker_start(0); worker_start(1);
    unsigned long pt; pthread_create(&pt, 0, poller, 0);
    printf("input=%s windows=%d demod_extra_us=%u capture_us=%u\n", real ? argv[4] : "synthetic", windows, g_host_spin_us, cap_us);
    enum { NR = 6 }; u32 nws[NR] = { 1, 2, 3, 2, 3, 1 };
    struct runres rs[NR];
    for (int i = 0; i < NR; i++) rs[i] = run(nws[i], windows, cap_us, real);
    for (int i = 0; i < NR; i++)
        printf("workers=%u  wall/window=%.2f ms  job=%.2f ms (demod %.2f)  overlap_k_k-1=%d/%d overlap_k_k-2=%d/%d  publish_order_bad=%d seq_not_increasing=%d seq_step_not_1=%d\n",
               nws[i], rs[i].wall_per_win_ms, rs[i].job_ms, rs[i].dem_ms, rs[i].overlap_pairs, windows - 1, rs[i].overlap2, windows - 2, rs[i].order_bad, rs[i].seq_bad, rs[i].frames_bad);
    g_stop = 1; pthread_join(pt, 0);
    printf("canvas poller: %u reads, max seq %u, backwards steps seen %u\n", g_poll_n, g_poll_max, g_poll_back);
    int bad = 0;
    for (int i = 0; i < NR; i++) bad += rs[i].order_bad + rs[i].seq_bad + rs[i].frames_bad;
    bad += g_poll_back + ubad;
    printf("RESULT: %s\n", bad ? "FAIL" : "PASS (order/seq)");
    __atomic_store_n(&g_wexit, 1u, __ATOMIC_RELAXED);
    return bad ? 1 : 0;
}
