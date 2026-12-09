/* cs_hosttest.c - host test of the follower rules in s2_csring.h (the same header the hook includes).
 * Model: virtual time in microseconds. A 2 MiB ring is written by the DMA at 122.88 B/us (15.36 MS/s x 8 B); every 32 B block
 * carries a tag = its absolute block number, so a reader can tell fresh data from data the writer already overwrote.
 * A window is "good" only if its tags are consecutive (time order, no overwrite). The reader pays virtual time per byte.
 * PASS = (1) normal reader: every window CS_OK, 0 corrupt; (2) slow reader: CS_LAPPED and 0 corrupt accepted; (3) random
 * interrupt stalls: 0 corrupt accepted among CS_OK windows, laps seen; (4) writer stop: CS_DEAD; (5) bad wr pointer:
 * CS_NOPROGRESS; (6) arm count over 60 s: old per-window re-arm ~1500, cs <= 4; (7) NEGATIVE CONTROL: a follower without
 * the lap check must show corrupt windows (else the test is blind).
 * Build: gcc -O2 -Wall -I. -o cs_hosttest cs_hosttest.c ; run ./cs_hosttest */
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include "s2_csring.h"
static uint32_t g_ring = 2u * 1024u * 1024u, g_win = 256u * 1024u; static double g_rate = 122.88;   /* case 8 switches these to the real hook values */
#define RING_B   g_ring  /* ring size, bytes (2 MiB = 17 ms at the writer rate) */
#define WIN_B    g_win  /* window: 256 KiB = 2.1 ms of signal */
#define WR_RATE  g_rate /* default 122.88 */                 /* writer bytes per microsecond: 15.36 MS/s x 8 B */
#define TICK_US  1000.0                 /* one o->delay() tick: 1 ms (step7: was 100 us; live probe_us=998 for VTASK_DELAY(1), try6 diag) */
#define POLL_US  1.0                    /* cost of reading the wr pointer register */

struct sim {
    double t;                 /* virtual time, us */
    double wstop_at;          /* writer stops at this time (< 0: never) */
    double wresume_at;        /* step7: writer resumes at this time (< 0: never); the stop is then a pause and the pointer continues where it froze */
    double wr_extra;          /* bytes written before stop are frozen at wstop_at; resume shifts nothing in this model */
    double rd_rate;           /* reader bytes per us while following (read + demod) */
    double stall_prob;        /* chance per block of an interrupt stall before the read */
    double stall_max_us;
    int bad_wr;               /* wr pointer register reads out of range */
    int lap_check;            /* 0 = naive follower (negative control uses its own loop) */
    uint64_t last_tag; int have_tag; int corrupt; int blocks_seen;
    uint32_t rnd;
};
static uint32_t rnd(struct sim *s) { s->rnd = s->rnd * 1664525u + 1013904223u; return s->rnd >> 8; }
static double wr_bytes_at(const struct sim *s, double t) { if (s->wstop_at >= 0 && t > s->wstop_at) { if (s->wresume_at >= 0 && t > s->wresume_at) t -= s->wresume_at - s->wstop_at; else t = s->wstop_at; } return t < 0 ? 0 : t * WR_RATE; }
static uint64_t wr_blocks(const struct sim *s) { return (uint64_t)wr_bytes_at(s, s->t) / 32u; }   /* whole 32 B blocks written so far */
static uint32_t op_wr_off(void *c) { struct sim *s = c; s->t += POLL_US; if (s->bad_wr) return 0xffffffffu; return (uint32_t)((wr_blocks(s) * 32u) % RING_B); }
static void op_delay(void *c) { struct sim *s = c; s->t += TICK_US; }
static void op_reset(void *c) { struct sim *s = c; s->have_tag = 0; s->corrupt = 0; }
/* tag in ring slot (off/32) at time t: the newest absolute block number <= writer block that maps to that slot */
static uint64_t tag_at(const struct sim *s, uint32_t off)
{
    uint64_t w = wr_blocks(s), n = RING_B / 32u, slot = off / 32u;
    if (w < slot) return slot;                          /* never written yet: treated as block 'slot' (cannot happen after warm-up) */
    return slot + ((w - slot) / n) * n;                 /* newest written block in this slot (blocks < w are complete) */
}
static void op_block(void *c, uint32_t rd, uint32_t quads)
{
    struct sim *s = c;
    if (s->stall_prob > 0 && (rnd(s) % 10000) < s->stall_prob * 10000.0) s->t += (rnd(s) % 1000) / 1000.0 * s->stall_max_us;   /* interrupt between wr poll and read */
    for (uint32_t q = 0; q < quads; q++) {
        uint64_t tg = tag_at(s, rd + q * 32u);
        if (s->have_tag && tg != s->last_tag + 1u) s->corrupt = 1;      /* non-consecutive = overwritten or jumped */
        s->last_tag = tg; s->have_tag = 1;
        s->t += 32.0 / s->rd_rate;
    }
    s->blocks_seen++;
}
static uint32_t op_now(void *c) { return (uint32_t)((struct sim *)c)->t; }
static struct cs_ops OPS = { op_wr_off, op_delay, op_reset, op_block, 0, op_now };

/* run n windows spaced by gap_us of host time; count outcomes */
struct res { int ok, lapped, dead, noprog, other, corrupt_ok, corrupt_any; uint32_t laps; };
static struct res run(struct sim *s, int n, double gap_us)
{
    struct res r; memset(&r, 0, sizeof r);
    struct cs_ops o = OPS; o.ctx = s;
    struct cs_stats st; memset(&st, 0, sizeof st);
    for (int i = 0; i < n; i++) {
        s->corrupt = 0;
        int rc = cs_window(&o, RING_B, WIN_B, &st);
        if (rc == CS_OK) { r.ok++; if (s->corrupt) r.corrupt_ok++; }
        else if (rc == CS_LAPPED) r.lapped++; else if (rc == CS_DEAD) r.dead++; else if (rc == CS_NOPROGRESS) r.noprog++; else r.other++;
        if (s->corrupt) r.corrupt_any++;
        s->t += gap_us;
    }
    r.laps = st.laps;
    return r;
}
/* negative control: same walk, NO lap checks at all (what a naive follower does) */
static struct res run_naive(struct sim *s, int n, double gap_us)
{
    struct res r; memset(&r, 0, sizeof r);
    for (int i = 0; i < n; i++) {
        uint32_t wr = op_wr_off(s);
        uint32_t rd = (wr + RING_B - (WIN_B + 0x1000u) % RING_B) % RING_B & ~31u, done = 0;   /* the OLD naive follower: starts a window behind the writer */
        op_reset(s);
        while (done < WIN_B) {
            uint32_t q = (WIN_B - done) / 32u; if (q > CS_BLOCK_QUADS) q = CS_BLOCK_QUADS;
            uint32_t to_end = (RING_B - rd) / 32u; if (q > to_end) q = to_end;
            op_block(s, rd, q); rd += q * 32u; if (rd >= RING_B) rd = 0; done += q * 32u;
        }
        r.ok++; if (s->corrupt) r.corrupt_ok++;
        s->t += gap_us;
    }
    return r;
}
static void init(struct sim *s, double rate) { memset(s, 0, sizeof *s); s->wstop_at = -1; s->wresume_at = -1; s->rd_rate = rate; s->rnd = 777; s->t = 40000.0; }   /* start 40 ms in: ring warm */

static int fails;
static void verdict(const char *what, int ok, const char *fmt, ...) { (void)fmt; printf("%s %s\n", ok ? "PASS" : "FAIL", what); if (!ok) fails++; }

int main(void)
{
    struct sim s; struct res r; char b[160];
    /* 1 normal: reader 217 B/us (= 23 cyc per sample at 625 MHz, fm_block) */
    init(&s, 217.0); r = run(&s, 400, 3000.0);
    snprintf(b, sizeof b, "normal reader: %d/400 CS_OK, corrupt accepted %d, laps %u", r.ok, r.corrupt_ok, r.laps);
    verdict(b, r.ok == 400 && r.corrupt_ok == 0 && r.laps == 0, 0);
    /* 2 slow reader: 10 B/us, the writer outruns it (try6: a window started AT the writer needs reader < ~11 B/us to lap at 256 KiB). Lap = jump + keep going, give up after CS_LAP_GIVEUP jumps */
    init(&s, 10.0); r = run(&s, 20, 3000.0);
    snprintf(b, sizeof b, "slow reader 10 B/us: %d CS_LAPPED (gave up) of 20, ok %d, corrupt accepted %d, laps %u", r.lapped, r.ok, r.corrupt_ok, r.laps);
    verdict(b, r.lapped == 20 && r.corrupt_ok == 0 && r.laps >= 20u * CS_LAP_GIVEUP, 0);
    init(&s, 20.0); r = run(&s, 20, 3000.0);   /* 20 B/us: writer-limited start at the writer leaves room (avail stays < 3/4 ring): window valid, no lap needed */
    snprintf(b, sizeof b, "reader 20 B/us (start at writer): ok %d lapped %d, corrupt accepted %d, laps %u", r.ok, r.lapped, r.corrupt_ok, r.laps);
    verdict(b, r.corrupt_ok == 0 && r.ok + r.lapped == 20, 0);
    /* 3 random interrupt stalls up to 10 ms (< ring time 17 ms) before block reads */
    init(&s, 217.0); s.stall_prob = 0.15; s.stall_max_us = 10000.0; r = run(&s, 2000, 3000.0);
    snprintf(b, sizeof b, "stalls<=10ms: ok %d lapped %d, laps %u, corrupt accepted %d", r.ok, r.lapped, r.laps, r.corrupt_ok);
    verdict(b, r.corrupt_ok == 0 && r.laps > 0 && r.ok > 0, 0);
    /* 3b heavier stalls up to 40 ms (> ring time 17 ms): needs the clock rule (fix 3) */
    init(&s, 217.0); s.stall_prob = 0.15; s.stall_max_us = 40000.0; r = run(&s, 2000, 3000.0);
    snprintf(b, sizeof b, "stalls<=40ms (longer than one ring pass): ok %d lapped %d, laps %u, corrupt accepted %d", r.ok, r.lapped, r.laps, r.corrupt_ok);
    verdict(b, r.corrupt_ok == 0 && r.laps > 0, 0);
    /* 3c same without a clock (now_us = NULL): pointer-only rule has a blind spot, shown as INFO (what fix 3 removes) */
    OPS.now_us = 0; init(&s, 217.0); s.stall_prob = 0.15; s.stall_max_us = 10000.0; r = run(&s, 2000, 3000.0);
    printf("INFO no clock, stalls<=10ms: corrupt accepted %d of %d ok (the blind spot; with the clock it is 0)\n", r.corrupt_ok, r.ok);
    OPS.now_us = op_now;
    /* 4 writer stop */
    init(&s, 217.0); s.wstop_at = s.t + 5000.0; r = run(&s, 5, 3000.0);      /* stops during window 2; windows 3.. see a frozen pointer */
    snprintf(b, sizeof b, "writer stop between windows: ok %d dead %d, corrupt accepted %d (stop falls inside a window: that window is still valid)", r.ok, r.dead, r.corrupt_ok);
    verdict(b, r.dead >= 1 && r.ok >= 1 && r.corrupt_ok == 0, 0);
    init(&s, 217.0); s.wstop_at = s.t - 1000.0; r = run(&s, 1, 0.0);     /* already stopped before the window starts */
    snprintf(b, sizeof b, "writer already stopped at window start: dead %d noprog %d ok %d", r.dead, r.noprog, r.ok);
    verdict(b, r.dead == 1, 0);
    /* step7 (try6 dead windows): ring pauses X ms inside a window then resumes. Must come back CS_OK (no dead, no re-arm, no long backoff),
     * corrupt accepted 0, and the window must end within pause + 15 ms of its start. 2 ms is below CS_PAUSE_POLLS (ridden through); 20 and 180 ms
     * (one radio gain step) restart the window at the writer. */
    { static const double pz[] = { 2000.0, 20000.0, 180000.0, 240000.0 };
      for (unsigned i = 0; i < sizeof pz / sizeof *pz; i++) {
        init(&s, 217.0); double t0 = s.t; s.wstop_at = t0 + 500.0; s.wresume_at = s.wstop_at + pz[i];
        r = run(&s, 1, 0.0); double dur = s.t - t0;
        struct cs_arm a; memset(&a, 0, sizeof a); a.arms = 1; a.armed_ctl = 0x1234u; a.last_arm_tick = 0u; a.backoff = CS_BACKOFF0_TICKS * 2u;   /* a ring armed 5 s ago */
        int d = cs_arm_decide(&a, 5000u, 0x1234u, 1);                    /* next request: ring still ours, window was ok -> reuse, no arm, no wait */
        snprintf(b, sizeof b, "STEP7 ring pauses %.0f ms then resumes: ok %d dead %d noprog %d corrupt accepted %d, window took %.1f ms, next request decision %d (0 = reuse)", pz[i] / 1000.0, r.ok, r.dead, r.noprog, r.corrupt_ok, dur / 1000.0, d);
        verdict(b, r.ok == 1 && r.dead == 0 && r.noprog == 0 && r.corrupt_ok == 0 && dur < pz[i] + 15000.0 && d == CS_ARM_REUSE, 0);
      } }
    /* step7: ring TRULY stopped (never resumes) must still be dead, reported after about CS_DEAD_POLLS ms and not earlier */
    init(&s, 217.0); { double t0 = s.t; s.wstop_at = t0 + 500.0; r = run(&s, 1, 0.0); double dur = s.t - t0;
      snprintf(b, sizeof b, "STEP7 ring truly stopped: dead %d ok %d, judged after %.0f ms (>= 200, <= 400)", r.dead, r.ok, dur / 1000.0);
      verdict(b, r.dead == 1 && r.ok == 0 && dur >= 200000.0 && dur <= 400000.0, 0); }
    /* step7: a pause LONGER than the dead limit (400 ms) is judged dead */
    init(&s, 217.0); { s.wstop_at = s.t + 500.0; s.wresume_at = s.wstop_at + 400000.0; r = run(&s, 1, 0.0);
      snprintf(b, sizeof b, "STEP7 pause 400 ms (> dead limit): dead %d", r.dead); verdict(b, r.dead == 1, 0); }
    /* step7: backoff does not escalate after a healthy life: ring alive 5 s then dead -> next backoff 250; alive 0.5 s -> doubles */
    { struct cs_arm a; memset(&a, 0, sizeof a); uint32_t ctl = 0x1234u;
      cs_arm_done(&a, 0u, ctl); cs_mark_dead_at(&a, 5000u); cs_arm_done(&a, 5300u, ctl); uint32_t b1 = a.backoff;
      cs_mark_dead_at(&a, 5800u); cs_arm_done(&a, 6100u, ctl); uint32_t b2 = a.backoff;
      cs_mark_dead_at(&a, 6500u); cs_arm_done(&a, 7000u, ctl); uint32_t b3 = a.backoff;
      cs_mark_dead_at(&a, 12000u); cs_arm_done(&a, 12300u, ctl); uint32_t b4 = a.backoff;
      snprintf(b, sizeof b, "STEP7 backoff: after 5 s life %u, after 0.5 s life %u, again short %u, after 5.5 s life %u", b1, b2, b3, b4);
      verdict(b, b1 == CS_BACKOFF0_TICKS && b2 == 2u * CS_BACKOFF0_TICKS && b3 == 4u * CS_BACKOFF0_TICKS && b4 == CS_BACKOFF0_TICKS, 0); }
    /* 5 invalid wr pointer */
    init(&s, 217.0); s.bad_wr = 1; r = run(&s, 1, 0.0);
    snprintf(b, sizeof b, "bad wr pointer: noprogress %d dead %d ok %d", r.noprog, r.dead, r.ok);
    verdict(b, r.noprog == 1, 0);
    /* 6 arm policy over 60 s: windows every 40 ms (25/s). old = arm per window; cs = cs_arm_decide. Ring dies at 20 s (writer only restarts on an arm). */
    {
        const uint32_t ctl = 0x1234u;   /* the DUMP_CTL value we want (any non-zero constant here) */
        int old_arms = 0, windows = 0; struct cs_arm a; memset(&a, 0, sizeof a);
        int dead_at_20 = 0, writer_alive = 1;
        for (uint32_t ms = 0; ms < 60000u; ms += 40u, windows++) {
            old_arms++;                                              /* old policy: re-arm for every window */
            if (ms >= 20000u && ms < 20040u) { writer_alive = 0; dead_at_20 = 1; }
            int d = cs_arm_decide(&a, ms, ctl, 1);
            if (d == CS_ARM_NOW) { cs_arm_done(&a, ms, ctl); writer_alive = 1; }
            else if (!writer_alive && d == CS_ARM_REUSE) cs_mark_dead(&a);   /* window found the ring dead */
        }
        (void)dead_at_20;
        snprintf(b, sizeof b, "arms in 60 s (%d windows): old per-window %d, cs %u (reuses %u, dead %u)", windows, old_arms, a.arms, a.reuses, a.dead_n);
        verdict(b, old_arms >= 1500 && a.arms <= 4 && a.arms >= 2, 0);
    }
    /* 7 negative control: naive follower, no lap check, slow reader 20 B/us and also the stall case */
    init(&s, 10.0); r = run_naive(&s, 20, 3000.0);
    int c1 = r.corrupt_ok;
    init(&s, 217.0); s.stall_prob = 0.15; s.stall_max_us = 10000.0; r = run_naive(&s, 2000, 3000.0);
    snprintf(b, sizeof b, "NEGATIVE CONTROL (no lap check): corrupt windows accepted: slow(10 B/us) %d/20, stalls %d/2000 (must be > 0)", c1, r.corrupt_ok);
    verdict(b, c1 > 0 && r.corrupt_ok > 0, 0);
    /* 8 WHY LAPPED 1209: the try 4 live case. Real ring 0x1e0000 (1,966,080 B), writer 123 B/us (measured), window 162816 pairs x 8 B
     * = 1,302,528 B (daemon ask, hook_m7pick_cs.c CS_OUT_MAX), reader = their discriminator ~23 cyc/sample + ~1.5 LUT = 24.5 cyc
     * per 8-B sample at 625 cyc/us = 204 B/us. Old code lapped every window after ~1.3 ms (oldest-byte gap grew past 3/4 ring). */
    g_ring = 0x1e0000u; g_win = 162816u * 8u; g_rate = 123.0;
    init(&s, 204.0); r = run(&s, 200, 3000.0);
    snprintf(b, sizeof b, "TRY4 CASE real ring/window/123 B/us/204 B/us reader: %d/200 CS_OK, lapped %d, laps %u, corrupt accepted %d", r.ok, r.lapped, r.laps, r.corrupt_ok);
    verdict(b, r.ok == 200 && r.corrupt_ok == 0, 0);
    init(&s, 100.0); r = run(&s, 20, 3000.0);      /* reader slower than the writer (100 < 123 B/us): must still lap, never accept corrupt */
    snprintf(b, sizeof b, "TRY4 CASE slow reader 100 B/us: %d lapped, ok %d, corrupt accepted %d", r.lapped, r.ok, r.corrupt_ok);
    verdict(b, r.lapped + r.ok == 20 && r.corrupt_ok == 0, 0);
    /* try6: reader speed sweep at the real ring/window/writer: >= 123 B/us must show 0 laps; slower must count laps and accept no corrupt field */
    { static const double sp[] = { 123.0, 130.0, 150.0, 217.0 };
      for (unsigned i = 0; i < sizeof sp / sizeof *sp; i++) {
        init(&s, sp[i]); r = run(&s, 200, 3000.0);
        snprintf(b, sizeof b, "TRY6 reader %.0f B/us (>= writer 123): %d/200 CS_OK, laps %u, corrupt accepted %d", sp[i], r.ok, r.laps, r.corrupt_ok);
        verdict(b, r.ok == 200 && r.laps == 0 && r.corrupt_ok == 0, 0);
      } }
    init(&s, 40.0); r = run(&s, 20, 3000.0);
    snprintf(b, sizeof b, "TRY6 reader 40 B/us (slower): ok %d lapped %d, laps %u (must be > 0), corrupt accepted %d (must be 0)", r.ok, r.lapped, r.laps, r.corrupt_ok);
    verdict(b, r.laps > 0 && r.corrupt_ok == 0 && r.ok + r.lapped == 20, 0);
    g_ring = 2u * 1024u * 1024u; g_win = 256u * 1024u; g_rate = 122.88;
    printf("%s\n", fails ? "RESULT: FAIL" : "RESULT: PASS");
    return fails != 0;
}
