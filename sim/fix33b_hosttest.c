/* fix33 host test = fix28_hosttest (unchanged checks, run on fix33's own text) + section C: overlap hint / bit29-30 trailer handling.
 * (copy of fix28 host test, compiled from the daemon's own text (fix28_hosttest.sh extracts bulk_xfer .. s2_recv of
 * s2_sdr_daemon_fix28.c into m7_block.h):
 *  A. trailer check/strip + set-m7 request words (as before 12-08b);
 *  B. (12-08b) a FAKE USB device that answers requests in order like the hook (cmd 16/18 reply = header + payload, the bundled
 *     R32 gain reply right behind it, ping): proves that after a refused cmd-18 reply ("m7-failtest", or a bad trailer from the
 *     device) and after a broken stream ("m7-failtest stream") the NEXT cmd-16 request reads its OWN reply (stream in step),
 *     m7 = off-FALLBACK, and a new daemon's startup resync removes a stale reply before the ping.
 * Not covered: main-loop branch order, analog.cmd parsing, analog.status text (proven live). */
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <time.h>
typedef uint8_t u8; typedef uint32_t u32; typedef uint64_t u64; typedef int32_t s32; typedef int64_t s64;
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
static u64 now_us(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (u64)t.tv_sec * 1000000u + (u64)t.tv_nsec / 1000u; }
static void mset(void *d, u8 v, size_t n) { memset(d, v, n); }
static char errlog[8192];
static void err_str(const char *s) { strncat(errlog, s, sizeof errlog - strlen(errlog) - 1); }
static char *buf_str(char *p, const char *s) { while (*s) *p++ = *s++; *p = 0; return p; }
static char *buf_u64(char *p, u64 v) { return p + sprintf(p, "%llu", (unsigned long long)v); }
/* ---- fake device: IN pipe = FIFO of transfers ---- */
#define QN 64
static u8 qbuf[QN][70000]; static u32 qlen[QN], qoff[QN], qh, qt;
static u32 dev_ovflags;   /* fix33: bits ORed into the trailer mode word (0x20000000 armed, 0x40000000 overrun) */
static int dev_bad_magic;   /* 1 = next cmd-18 reply carries a wrong trailer magic (a real "content" failure) */
static u32 PAYN = 5000u;
static void q_push(const void *d, u32 n) { memcpy(qbuf[qt % QN], d, n); qlen[qt % QN] = n; qoff[qt % QN] = 0; qt++; }
static u32 q_bytes(void) { u32 b = 0; for (u32 i = qh; i < qt; i++) b += qlen[i % QN] - qoff[i % QN]; return b; }
static void put(u8 *p, u32 v) { p[0] = v; p[1] = v >> 8; p[2] = v >> 16; p[3] = v >> 24; }
static void pay16(u8 *p, u32 seed) { for (u32 i = 0; i < PAYN; i++) p[i] = (u8)((i + seed) * 2654435761u >> 24); }
static void dev_answer(const struct odji_req *r)
{
    static u8 pl[70000]; struct odji_rsp h = { ODJI_MAGIC, r->cmd, 0x731d8001u, 0 };
    if (r->cmd == CMD_FM_DEMOD || r->cmd == CMD_FM_DEMOD_FAST) {
        pay16(pl, r->a1); h.len = PAYN;
        if (r->cmd == CMD_FM_DEMOD_FAST) { put(pl + PAYN, dev_bad_magic ? 0x12345678u : M7_TRAILER_MAGIC); dev_bad_magic = 0;
            put(pl + PAYN + 4, (r->a2 >> 24) | dev_ovflags); put(pl + PAYN + 8, 777u); put(pl + PAYN + 12, 55u); h.len += 16u; }
        q_push(&h, 16); q_push(pl, h.len);
    } else if (r->cmd == CMD_R32) { h.status = 0; h.len = 4; q_push(&h, 16); put(pl, 0xec000000u | r->a0); q_push(pl, 4); }
    else if (r->cmd == CMD_PING) { h.status = 0; h.len = 32; memset(pl, 0x5a, 32); q_push(&h, 16); q_push(pl, 32); }
}
static long sys_ioctl(int fd, unsigned long req, void *arg)
{
    (void)fd; (void)req; struct usbdevfs_bulktransfer *bt = arg;
    if (bt->ep == EP_OUT) { dev_answer((const struct odji_req *)bt->data); return bt->len; }
    if (qh == qt) return -110;   /* ETIMEDOUT: nothing queued */
    u32 i = qh % QN, rem = qlen[i] - qoff[i], n = rem < bt->len ? rem : bt->len;
    memcpy(bt->data, qbuf[i] + qoff[i], n); qoff[i] += n; if (qoff[i] == qlen[i]) qh++;
    return n;
}
#include "m7_block.h"
static int s2_cmd(int fd, u32 cmd, u32 a0, u32 a1, u32 a2, u32 a3, struct odji_rsp *rsp, void *payload, u32 max_len, u32 tmo)
{   /* copy of the daemon's s2_cmd (4 lines, outside the extracted block) */
    if (s2_send(fd, cmd, a0, a1, a2, a3) != 0) return -1;
    return s2_recv(fd, cmd, rsp, payload, max_len, tmo);
}
static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)
static u8 rbuf[70000], ref[70000];
/* one window the way the main loop asks it: cmd 18 (m7 on) or 16, a1 = antenna mask used as payload seed */
static int window(u32 seed, struct odji_rsp *rsp)
{
#ifdef OLD
    u32 c = g_m7 >= 0 && !g_m7_fb ? CMD_FM_DEMOD_FAST : CMD_FM_DEMOD;
#else
    u32 c = fm_cmd();
#endif
    int r = s2_cmd(0, c, 30u << 16, seed, c == CMD_FM_DEMOD_FAST ? (82944u | (u32)g_m7 << 24) : 82944u, 0xffffu, rsp, rbuf, sizeof rbuf, 3000);
    pay16(ref, seed);
    return r == 0 ? (rsp->len == PAYN && memcmp(rbuf, ref, PAYN) == 0 ? 0 : 2) : r;
}
int main(int argc, char **argv)
{
    struct odji_rsp rsp;
    g_wt_on = 1u; g_gain_on = 1u;   /* as live: every capture read bundles the R32 gain read */
#ifdef OLD
    /* OLD source: same device fault (bad trailer magic on one cmd-18 reply), then cmd 16 as the old main loop did */
    dev_bad_magic = 1; int r1 = window(1, &rsp); g_m7 = -1; g_m7_fb = 1;
    int r2 = window(2, &rsp);
    printf("OLD: refused cmd18 -> %d; next cmd16 -> %d (%s); bytes left queued %u\n", r1, r2, r2 == 0 ? "ok" : "FAILS = bug reproduced", q_bytes());
    (void)argc; (void)argv; return r2 == 0;
#else
    /* A. trailer strip + request words */
    static u8 a16[200000], a18[200016]; u32 n = 162832u;
    FILE *f = argc > 1 ? fopen(argv[1], "rb") : 0;
    if (f) { n = (u32)fread(a16, 1, sizeof a16, f); fclose(f); } else for (u32 i = 0; i < n; i++) a16[i] = (u8)(i * 2654435761u >> 24);
    memcpy(a18, a16, n); put(a18 + n, M7_TRAILER_MAGIC); put(a18 + n + 4, 2u); put(a18 + n + 8, 1234567u); put(a18 + n + 12, 89u);
    u32 len = n + 16u;
    CHECK(m7_strip_trailer(0u, &len, a18) == 0); CHECK(len == n); CHECK(memcmp(a16, a18, n) == 0);
    CHECK(g_m7_n == 1u && g_m7_mode_used == 2u && g_m7_cd[0] == 1234567u && g_m7_cu[0] == 89u);
    len = n + 16u; put(a18 + n, 0x12345678u); g_m7_bad_why = 0;
    CHECK(m7_strip_trailer(0u, &len, a18) != 0 && len == n + 16u && strcmp(g_m7_bad_why, "magic") == 0);
    len = 31u; CHECK(m7_strip_trailer(0u, &len, a18) != 0 && strcmp(g_m7_bad_why, "short") == 0);
    len = 0u;  CHECK(m7_strip_trailer(0u, &len, a18) != 0);              /* old hook answering an unknown cmd with len 0 */
    len = n + 16u; put(a18 + n, M7_TRAILER_MAGIC);
    { u32 l2 = len; CHECK(m7_strip_trailer(0x731d8001u, &l2, a18) == 0); }   /* real capture status word (wrap bit set) must pass */
    CHECK(g_m7 == 2 && fm_cmd() == 18u && fm_a2(82944u) == (82944u | 2u << 24));
    g_m7 = 0; CHECK(fm_a2(82944u) == 82944u && fm_cmd() == 18u);
    g_m7 = -1; CHECK(fm_cmd() == 16u && fm_a2(82944u) == 82944u);      /* off = exactly fix26's request */
    /* B. fake USB */
    g_m7 = 2; g_m7_fb = 0; g_m7_bad_why = 0;
    CHECK(window(1, &rsp) == 0 && q_bytes() == 0 && g_wt_rcv.gain_ok == 1u);                     /* B1 normal cmd 18 */
    g_m7_failtest = 1;                                                                           /* B2 m7-failtest */
    CHECK(window(2, &rsp) == 1); CHECK(g_m7 == -1 && g_m7_fb == 1 && strcmp(g_m7_fb_why, "failtest") == 0);
    CHECK(q_bytes() == 0 && g_usb_resync_n == 0u);                                               /* in step, nothing to drain */
    for (u32 k = 3; k < 8; k++) CHECK(window(k, &rsp) == 0);                                     /* cmd 16 flows */
    g_m7 = 1; g_m7_fb = 0; dev_bad_magic = 1;                                                    /* B3 device sends a bad trailer */
    CHECK(window(8, &rsp) == 1 && g_m7 == -1 && strcmp(g_m7_fb_why, "magic") == 0 && q_bytes() == 0);
    CHECK(window(9, &rsp) == 0);
    g_m7 = 2; g_m7_fb = 0; g_m7_failtest = 2;                                                     /* B4 m7-failtest stream: payload+trailer and the R32 reply are drained */
    CHECK(window(10, &rsp) == -1); CHECK(g_m7 == -1 && strcmp(g_m7_fb_why, "failtest-stream") == 0);
    CHECK(g_usb_resync_n == 1u && g_usb_resync_bytes == PAYN + 16u + 16u + 4u && q_bytes() == 0 && g_usb_resync_err == -110);
    for (u32 k = 11; k < 15; k++) CHECK(window(k, &rsp) == 0);
    { struct odji_req q = { ODJI_MAGIC, CMD_FM_DEMOD, 30u << 16, 99u, 82944u, 0xffffu }; dev_answer(&q);   /* B5 stale reply of a killed daemon */
      struct odji_req g = { ODJI_MAGIC, CMD_R32, 0x712161a4u, 1u, 0, 0 }; dev_answer(&g);
      u32 pv[8]; CHECK(q_bytes() > 0); s2_resync(0, "startup"); CHECK(q_bytes() == 0 && g_usb_resync_n == 2u);
      CHECK(s2_cmd(0, CMD_PING, 0, 0, 0, 0, &rsp, pv, sizeof pv, 3000) == 0 && rsp.cmd == CMD_PING); }
    g_m7 = -1; g_m7_failtest = 1; CHECK(window(20, &rsp) == 0 && g_m7_failtest == 1);           /* B6 failtest never touches cmd 16 */
    /* C. fix33 overlap (g_ovl): everything above ran with g_ovl = 0 = fix32 behaviour */
    g_m7 = 2; g_m7_fb = 0; g_m7_bad_why = 0; g_ovl = 0; g_m7_failtest = 0;
    CHECK(req_a1(0x04u, 0x04u) == 0x04u && g_ov_hint_n == 0u);                       /* C1 off: a1 unchanged */
    dev_ovflags = 0x40000000u; CHECK(window(30, &rsp) == 0 && g_m7 == 2 && g_m7_mode_used == (2u | 0x40000000u));   /* C2 off: bit30 ignored exactly as fix32 */
    dev_ovflags = 0;
    g_ovl = 1;
    CHECK(req_a1(0x04u, 0x04u) == 0x0404u && req_a1(0x08u, 0x04u) == 0x0408u);
    CHECK(req_a1(0x04u, 0x08u) == 0x0804u);                                          /* C3 hint = next mask << 8 */
    CHECK(req_a1(0x0cu, 0x04u) == 0x0cu && req_a1(0x03u, 0x04u) == 0x03u);           /* pair mask (cmd 16 path): no hint */
    CHECK(req_a1(0x04u, 0u) == 0x04u);                                               /* no next mask: no hint */
    g_m7 = -1; CHECK(req_a1(0x04u, 0x04u) == 0x04u); g_m7 = 2;                       /* cmd 16: no hint */
    dev_ovflags = 0x20000000u; CHECK(window(31, &rsp) == 0 && g_ov_armed_n == 1u && g_m7 == 2);   /* C4 armed flag: window kept, counted */
    dev_ovflags = 0x60000000u; { u32 m0 = g_ov_over_n; int w = window(32, &rsp);
      CHECK(w == 1 && g_ov_over_n == m0 + 1u && g_m7 == 2 && g_m7_fb == 0 && q_bytes() == 0 && g_usb_resync_n == 2u); }   /* C5 overrun: window dropped, still cmd 18, stream in step, no fallback */
    CHECK(g_ov_dropped == 1u);   /* fix33b D1: the dropped window is flagged, so the main loop skips the USB reopen + 250 ms; old daemon: no such flag (compile fails) */
    g_ov_dropped = 0u;
    dev_ovflags = 0; CHECK(window(33, &rsp) == 0 && g_m7 == 2 && g_ov_drop == 0u);  /* C6 next window fine */
    CHECK(g_ov_dropped == 0u);   /* D2: a good window does not set it */
    /* fix33b D3: holdover clock with t_now OLDER than last_cvbs (2 workers): must stay in holdover (old code wrapped to ~2^64 -> serial cmd 5) */
    CHECK(cvbs_since(1000000ull, 1000500ull, 1, 1500000ull) <= 1500000ull);
    CHECK(cvbs_since(2000000ull, 1000000ull, 1, 1500000ull) == 1000000ull);
    CHECK(cvbs_since(5000000ull, 1000000ull, 1, 1500000ull) > 1500000ull);   /* really lost for > 1.5 s: still out */
    CHECK(cvbs_since(0ull, 0ull, 0, 1500000ull) > 1500000ull);              /* never locked: out */
    dev_bad_magic = 1; CHECK(window(34, &rsp) == 1 && g_m7 == -1);                  /* C7 real bad trailer still falls back with ovl on */
    g_ovl = 0;
    printf("--- daemon stderr seen by the test ---\n%s---\n", errlog);
    printf("%s (%u payload bytes, %s)\n", fails ? "FAILED" : "PASS", n, f ? argv[1] : "synthetic");
    return fails != 0;
#endif
}
