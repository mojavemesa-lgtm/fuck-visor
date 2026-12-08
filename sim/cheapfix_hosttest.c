/* cheapfix host test (12-08), compiled from the daemon's own text by cheapfix_hosttest.sh:
 *  TEST_A: startup ping of a NEW daemon after the old one was killed (job A, sim/patches/01-startup-ping-sync.patch).
 *          m7_block.h = bulk_xfer .. wt_mod of the (patched or not) fix30 source. Fake USB device on a VIRTUAL clock that
 *          answers requests in order, each after its service time (capture 300 ms = a slow/dead-phase capture), like the hook.
 *          Without s2_startup_ping (plain fix30) the startup is fix30.c:2460-2461 copied below: drain + ONE ping.
 *  TEST_B: dead-skip learning (job B, sim/patches/02-deadskip-toggle.patch). dsk_block.h = DSK-BEGIN..DSK-END of the patched
 *          source; TEST_B_OLD instead includes fix21's sk_* block (fix21.c:552-592) to show the old len==0 test never learns.
 * Harness parts adapted from sim/fix28_hosttest.c (types, fake device shape). Not covered: main-loop order, analog.cmd parsing,
 * status text, real USB timing (live test in notes/cheapfix-patches-1208.md). */
#include <stdio.h>
#include <string.h>
#include <stdint.h>
typedef uint8_t u8; typedef uint32_t u32; typedef uint64_t u64; typedef int32_t s32; typedef int64_t s64;
static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)
static char errlog[16384];
static void err_str(const char *s) { strncat(errlog, s, sizeof errlog - strlen(errlog) - 1); }
static char *buf_str(char *p, const char *s) { while (*s) *p++ = *s++; *p = 0; return p; }
static char *buf_u64(char *p, u64 v) { return p + sprintf(p, "%llu", (unsigned long long)v); }
static void mset(void *d, u8 v, size_t n) { memset(d, v, n); }
static u64 vnow;   /* virtual clock, us */
static u64 now_us(void) { return vnow; }

#ifdef TEST_A
#define CMD_PING 1u
#define CMD_R32 2u
#define CMD_IQ_CAPTURE 5u
#define CMD_FM_DEMOD 16u
#define CMD_FM_DEMOD_FAST 18u
#define M7_TRAILER_MAGIC 0x4d374658u
#define ODJI_MAGIC 0x494a444fu
#define EP_OUT 0x0bu
#define EP_IN 0x8bu
#define USBDEVFS_BULK 0xc0185502UL
struct __attribute__((packed)) odji_req { u32 magic, cmd, a0, a1, a2, a3; };
struct __attribute__((packed)) odji_rsp { u32 magic, cmd, status, len; };
struct usbdevfs_bulktransfer { u32 ep; u32 len; u32 timeout; u32 _pad; void *data; };
/* ---- fake device: IN pipe = FIFO of transfers, each available from its time on ---- */
#define QN 64
static u8 qbuf[QN][8192]; static u32 qlen[QN], qoff[QN], qh, qt; static u64 qat[QN];
static u64 dev_busy; static int dev_mute; static u32 PAYN = 5000u, CAP_US = 300000u;
static void q_push(const void *d, u32 n, u64 at) { memcpy(qbuf[qt % QN], d, n); qlen[qt % QN] = n; qoff[qt % QN] = 0; qat[qt % QN] = at; qt++; }
static u32 q_bytes(void) { u32 b = 0; for (u32 i = qh; i < qt; i++) b += qlen[i % QN] - qoff[i % QN]; return b; }
static void q_clear(void) { qh = qt = 0; dev_busy = 0; dev_mute = 0; }
static void pay16(u8 *p, u32 seed) { for (u32 i = 0; i < PAYN; i++) p[i] = (u8)((i + seed) * 2654435761u >> 24); }
static void dev_answer(const struct odji_req *r)
{   /* the hook serves requests one after another: reply time = max(now, previous reply) + service time */
    static u8 pl[8192]; struct odji_rsp h = { ODJI_MAGIC, r->cmd, 0x731d8001u, 0 };
    if (dev_mute) return;
    u64 t = (vnow > dev_busy ? vnow : dev_busy);
    if (r->cmd == CMD_FM_DEMOD) { t += CAP_US; pay16(pl, r->a1); h.len = PAYN; }
    else if (r->cmd == CMD_R32) { t += 500u; h.status = 0; h.len = 4; memset(pl, 0xec, 4); }
    else if (r->cmd == CMD_PING) { t += 1000u; h.status = 0; h.len = 32; memset(pl, 0x5a, 32); }
    else return;
    q_push(&h, 16, t); q_push(pl, h.len, t); dev_busy = t;
}
static long sys_ioctl(int fd, unsigned long req, void *arg)
{
    (void)fd; (void)req; struct usbdevfs_bulktransfer *bt = arg;
    if (bt->ep == EP_OUT) { vnow += 50u; dev_answer((const struct odji_req *)bt->data); return bt->len; }
    u64 lim = vnow + (u64)bt->timeout * 1000u;
    if (qh == qt || qat[qh % QN] > lim) { vnow = lim; return -110; }   /* ETIMEDOUT */
    u32 i = qh % QN; if (qat[i] > vnow) vnow = qat[i];
    u32 rem = qlen[i] - qoff[i], n = rem < bt->len ? rem : bt->len;
    memcpy(bt->data, qbuf[i] + qoff[i], n); qoff[i] += n; if (qoff[i] == qlen[i]) qh++;
    vnow += 20u;
    return n;
}
#include "m7_block.h"
static int s2_cmd(int fd, u32 cmd, u32 a0, u32 a1, u32 a2, u32 a3, struct odji_rsp *rsp, void *payload, u32 max_len, u32 tmo)
{   /* copy of the daemon's s2_cmd (outside the extracted block) */
    if (s2_send(fd, cmd, a0, a1, a2, a3) != 0) return -1;
    return s2_recv(fd, cmd, rsp, payload, max_len, tmo);
}
static int startup(void)
{
    struct odji_rsp rsp; u32 pinfo[8] = {0};
#ifdef HAVE_SP
    int r = s2_startup_ping(0, &rsp, pinfo, sizeof pinfo);
#else   /* plain fix30, s2_sdr_daemon_fix30.c:2460-2461 */
    s2_resync(0, "startup");
    int r = s2_cmd(0, CMD_PING, 0, 0, 0, 0, &rsp, pinfo, sizeof(pinfo), 3000);
#endif
    if (r == 0 && (rsp.cmd != CMD_PING || pinfo[0] != 0x5a5a5a5au)) r = 9;
    return r;
}
static u8 rbuf[70000], ref[70000];
static int window_ok(u32 seed)
{   /* one normal capture after startup (cmd 16 + the bundled R32): must read its OWN reply, stream empty after */
    struct odji_rsp rsp; g_m7 = -1;
    int r = s2_cmd(0, CMD_FM_DEMOD, 30u << 16, seed, 82944u, 0xffffu, &rsp, rbuf, sizeof rbuf, 3000);
    pay16(ref, seed);
    return r == 0 && rsp.len == PAYN && memcmp(rbuf, ref, PAYN) == 0 && q_bytes() == 0;
}
static void stale_req(u32 cmd, u32 seed) { struct odji_req q = { ODJI_MAGIC, cmd, 30u << 16, seed, 82944u, 0xffffu }; dev_answer(&q); }
static int run_case(const char *name, int expect_ok)
{
    u64 t0 = vnow; int r = startup(); u64 dt = vnow - t0;
    int ok = r == 0 && q_bytes() == 0 && window_ok(77u);
    printf("%-58s startup %s (r=%d) in %4llu ms virtual; then a normal window %s\n", name, r == 0 ? "OK  " : "FAIL",
           r, (unsigned long long)(dt / 1000u), ok ? "ok" : "not run/bad");
    if (expect_ok) CHECK(ok); else CHECK(r != 0);
    q_clear(); vnow += 1000000u; return r == 0;
}
int main(void)
{
    int okn = 0;
    g_wt_on = 1u; g_gain_on = 1u; vnow = 1000000u;
    /* S1: the killed daemon's capture reply + its R32 reply are ALREADY queued (fix28's B5 case) */
    stale_req(CMD_FM_DEMOD, 5u); { struct odji_req g = { ODJI_MAGIC, CMD_R32, 0x712161a4u, 1u, 0, 0 }; dev_answer(&g); }
    vnow = dev_busy + 1000u;
    okn += run_case("S1 stale reply+R32 already queued", 1);
    /* S2: the killed daemon's PRE-SENT capture is still being captured (300 ms, > RESYNC_QUIET_MS 200) when the drain runs */
    stale_req(CMD_FM_DEMOD, 6u);
    okn += run_case("S2 stale request still in capture (reply at +300 ms)", HAVE_SP_EXPECT);
    /* S3: half a payload queued now (old daemon killed mid-read) + a pre-sent capture still running */
    { static u8 junk[3000]; memset(junk, 0x33, sizeof junk); q_push(junk, sizeof junk, vnow); }
    stale_req(CMD_FM_DEMOD, 7u); { struct odji_req g = { ODJI_MAGIC, CMD_R32, 0x712161a4u, 1u, 0, 0 }; dev_answer(&g); }
    okn += run_case("S3 half payload queued + stale capture + R32 still coming", HAVE_SP_EXPECT);
    /* S4: header-less bytes arriving AFTER the drain (rest of a reply the hook was still pushing) */
    { static u8 junk[3000]; memset(junk, 0x44, sizeof junk); q_push(junk, sizeof junk, vnow + 300000u); dev_busy = vnow + 300000u; }
    okn += run_case("S4 mid-reply bytes arrive late (resync + 2nd ping)", HAVE_SP_EXPECT);
    /* S5: device never answers: must give up (no hang) */
    dev_mute = 1;
    { u64 t0 = vnow; int r = startup(); u64 dt = vnow - t0;
      printf("%-58s startup %s (r=%d) in %4llu ms virtual\n", "S5 device silent: must fail, not hang", r ? "fails as it must" : "WRONG", r, (unsigned long long)(dt / 1000u));
      CHECK(r != 0 && dt < 4000000u); q_clear(); }
    printf("--- daemon stderr seen by the test ---\n%s---\n", errlog);
    printf("%s: %d of 4 startup cases ok (%s)\n", fails ? "FAILED" : "PASS", okn,
#ifdef HAVE_SP
           "patched: s2_startup_ping"
#else
           "plain fix30 startup: S2-S4 are EXPECTED to fail"
#endif
    );
    return fails != 0;
}
#endif /* TEST_A */

#if defined(TEST_B) || defined(TEST_B_OLD)
static u32 g_wt_fitP;
#ifdef TEST_B
#include "dsk_block.h"
#define LEARN(end, len) dsk_learn(end, 1u, 1u, len)
#define NEDGE(t) g_dsk_n[t]
#else
#include "fix21_sk.h"
#define LEARN(end, len) sk_learn(end, 1u, 0u, len)
#define NEDGE(t) g_sk_n[t]
#endif
/* synthetic radio: period P = 507 ms, empty run (gain 0xec) from 290 to 430 ms of each cycle; a window = 16 ms capture +
 * 24 ms demod/USB, reply ends 40 ms after it starts; empty -> 16-byte reply, else a 160 KB picture reply */
#define P_US 507000u
#define DS 290000u
#define DE 430000u
static u32 empty_at(u64 t) { u64 ph = t % P_US; return ph >= DS && ph < DE; }
int main(void)
{
    g_wt_fitP = P_US;
    u64 t = 10000000u;
    for (int k = 0; k < 400; k++) { u32 e = empty_at(t); t += 40000u; LEARN(t, e ? 16u : 160000u); }   /* 16 s of windows */
    printf("edges learned: start=%u end=%u\n", NEDGE(0), NEDGE(1));
#ifdef TEST_B_OLD
    CHECK(NEDGE(0) == 0u && NEDGE(1) == 0u);   /* fix21 bug: len == 0 never true -> nothing learned */
    printf("%s (fix21 skip try2 learns nothing from 16-byte empty replies: bug reproduced = expected)\n", fails ? "FAILED" : "PASS");
#else
    CHECK(NEDGE(0) >= 3u && NEDGE(1) >= 3u);
    u64 eS, eE; CHECK(dsk_est(0u, &eS) && dsk_est(1u, &eE));
    s64 dS = (s64)(eS % P_US) - (s64)DS, dE = (s64)(eE % P_US) - (s64)DE;
    printf("estimated empty run start %llu ms (true %u), end %llu ms (true %u)\n", (unsigned long long)(eS % P_US / 1000u), DS / 1000u,
           (unsigned long long)(eE % P_US / 1000u), DE / 1000u);
    CHECK(dS >= 0 && dS < 45000 && dE >= 0 && dE < 45000);   /* stored = previous row end ~ capture start of the changed row: 0..1 window late */
    /* off (default): never defers */
    CHECK(g_dsk_on == 0u);
    u32 cap = 16000u; u64 base = t - t % P_US + P_US;
    CHECK(dsk_wake_at(base + 300000u, cap) == 0u);
    /* on: a request at 350 ms (inside the empty run) is held to ~the run end; a request at 100 ms is not held */
    dsk_set(1u);
    u64 w = dsk_wake_at(base + 350000u, cap);
    printf("deadskip on: request at 350 ms held until %lld ms (true run end %u ms)\n", w ? (long long)((w - base) / 1000u) : -1LL, DE / 1000u);
    CHECK(w >= base + DE && w < base + DE + 45000u);
    CHECK(dsk_wake_at(base + 100000u, cap) == 0u);
    /* wait GUARD names itself */
    g_dsk_at = base + 900000u; CHECK(dsk_wait_us(base) == DSK_SLEEP_MAX_US && g_dsk_cap == 1u);
    g_dsk_at = base + 50000u;  CHECK(dsk_wait_us(base) == 50000u && g_dsk_cap == 1u);
    /* wake trim: first window after a wake empty -> +10 ms; clamp counted */
    g_dsk_first = 1u; LEARN(t + 1000u, 16u); CHECK(g_dsk_adj == 10000 && g_dsk_early == 1u);
    for (int i = 0; i < 8; i++) { g_dsk_first = 1u; LEARN(t + 2000u, 16u); }
    CHECK(g_dsk_adj == DSK_ADJ_MAX && g_dsk_clamp >= 1u);
    /* failed rows and raw-path rows teach nothing */
    u32 n0 = g_dsk_n[0] + g_dsk_n[1]; dsk_learn(t + 3000u, 0u, 1u, 0u); dsk_learn(t + 4000u, 1u, 0u, 162832u); CHECK(g_dsk_n[0] + g_dsk_n[1] == n0);
    /* toggle off: no deferral, learned edges kept */
    dsk_set(0u); CHECK(dsk_wake_at(base + 300000u, cap) == 0u && g_dsk_n[0] >= 3u && g_dsk_adj == 0);
    printf("%s (deadskip learning + toggle + guards)\n", fails ? "FAILED" : "PASS");
#endif
    return fails != 0;
}
#endif
