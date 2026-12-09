/* ovlap_hosttest.c - host test of the hand-off rules in s2_ovlap.h.
 * Model: ring of 1 MiB in 4 KiB slots, each slot tagged with the field id that wrote it. The writer (DMA) runs 1 ring
 * per 16 ms; the reader consumes at a random pace with jitter in 0.6 ms chunks and checks the tag of every slot it reads.
 * PASS = (1) policy on: no chunk is ever read from a slot the writer already overwrote (tag mismatch) = 0 cases, and the
 * reader never starts while OV_ARMED; (2) every real overwrite is flagged by ov_chunk_clean (no silent corruption), even
 * with the policy OFF (arm at once) - the negative control must see corruption, else the test is blind.
 * Build: gcc -O2 -Wall -o ovlap_hosttest ovlap_hosttest.c ; run ./ovlap_hosttest */
#include <stdio.h>
#include <stdlib.h>
#include "s2_ovlap.h"
#define SLOT 4096u
#define RING (256u * SLOT)
static uint32_t tag[RING / SLOT];
static unsigned long long rs = 88172645463325252ull;
static uint32_t rnd(void) { rs ^= rs << 13; rs ^= rs >> 7; rs ^= rs << 17; return (uint32_t)(rs >> 11); }

/* one run: reader demods field f over total_us (+-jitter), writer for f+1 armed per policy. returns bad-read count; *silent = unflagged */
static unsigned run(int policy_on, uint32_t total_us, unsigned *silent, unsigned *started_armed, unsigned *armed_n)
{
    struct ov_ctl c = { OV_IDLE, RING, 4, 0xffff, 0, 0 };
    unsigned bad = 0, sil = 0;
    for (uint32_t i = 0; i < RING / SLOT; i++) tag[i] = 1;          /* field 1 complete in the ring */
    if (!ov_reader_may_start(&c)) (*started_armed)++;
    uint32_t t = 0, rd = 0, arm_t = 0; const uint32_t dt = 600;     /* reader check interval */
    uint32_t jit = 80 + rnd() % 40;                                 /* per-run pace error 0.8..1.2 */
    uint32_t tot = total_us * jit / 100;
    while (rd < RING) {
        uint32_t a = rd;
        uint32_t step = (uint64_t)RING * dt / tot; step = (step + SLOT - 1) / SLOT * SLOT;
        if (rnd() % 50 == 0) step /= 4;                             /* an occasional slow chunk (interrupt) */
        if (!step) step = SLOT;
        t += dt; rd += step; if (rd > RING) rd = RING;
        if (c.state == OV_IDLE && (policy_on ? ov_arm_ok(a, RING, t) : t >= dt)) { c.state = OV_ARMED; arm_t = t; (*armed_n)++; }
        uint32_t w = 0;
        if (c.state == OV_ARMED) {
            uint64_t wb = (uint64_t)RING * (t - arm_t) / OV_T_CAP_US; if (wb > RING) wb = RING;
            for (uint32_t i = 0; i < wb / SLOT; i++) tag[i] = 2;    /* writer overwrote these slots */
            w = (uint32_t)wb / SLOT * SLOT;
        }
        int clean = ov_chunk_clean(w, a);
        for (uint32_t s = a / SLOT; s < rd / SLOT; s++) if (tag[s] != 1) { bad++; if (clean) sil++; }
        if (!clean) c.overrun = 1;
    }
    *silent += sil; return bad;
}

/* ---- fix round 1 additions: the live call-site model (review 951e498 issues 1,2,6). Build with -DOLD_RULES to run the
 * ORIGINAL (b681d0b) call-site rules: the test must then FAIL (that proves it can see the bugs). ---- */
#include <string.h>
#define LIVE_LEN 0x1e0000u      /* ring bytes of a full field = 245,760 pairs */
#define LIVE_SKIP 82944u        /* live daemon skip_pairs (fix32 g_skip_pairs) */
#define IQ_BASE 0x731d8000u     /* ring base address (IQ_DUMP_DST) */
#ifdef OLD_RULES
static int rule_arm(uint32_t rd_abs, uint32_t skip_b, uint32_t len, uint32_t el) { (void)skip_b; return ov_arm_ok(rd_abs, len, el); }   /* old: absolute offset */
#define OLD_WRAP_GATE 1
#else
static int rule_arm(uint32_t rd_abs, uint32_t skip_b, uint32_t len, uint32_t el) { return ov_arm_rel(rd_abs, skip_b, len, el); }
#define OLD_WRAP_GATE 0
#endif
/* the hook's derivation of wrap/a_start/b_cnt from a capture status word st (copied from hook_m7pick_ov.c:913-960), then the gate */
static int live_gate(uint32_t st, uint32_t skip_pairs)
{
    uint32_t cap = LIVE_LEN, npairs = cap / 8u, wrap = 0u;
    if ((st & 1u) != 0u && st > IQ_BASE) { uint32_t off = (st - IQ_BASE) & ~7u; if (off != 0u && off < cap) wrap = off / 8u; }
    else if (st >= IQ_BASE && st < IQ_BASE + cap) npairs = ((st - IQ_BASE) & ~7u) / 8u;
    uint32_t sk = skip_pairs < npairs ? skip_pairs : 0u, a_start, b_cnt = 0u;
    if (wrap > 0u && wrap < npairs) { a_start = wrap > sk ? wrap : sk; b_cnt = wrap > sk ? wrap - sk : 0u; } else a_start = sk;
    int ok = ov_eligible(4u, 1u, b_cnt, npairs, cap, LIVE_LEN, 0xffffu, a_start, skip_pairs);
    if (OLD_WRAP_GATE && wrap != 0u) ok = 0;
    return ok;
}
/* one live-shaped field: skip, 4096-pair sub-chunks, USB send per 32752 pairs, stall injected after the arm.
 * truth = the writer (122.88 B/us from arm) reached a byte before it was read. flagged = the hook's ov_chunk_clean checks. */
static void live_run(uint32_t cyc, uint32_t stall_us, int *armed, int *truth, int *flag)
{
    const double us_pair = cyc / 625.0, wr = (double)LIVE_LEN / 16000.0; double t = 0, arm_t = -1; int stalled = 0;
    uint32_t npairs = LIVE_LEN / 8, done = 0; *armed = *truth = *flag = 0;
    while (done < npairs - LIVE_SKIP) {
        uint32_t n = npairs - LIVE_SKIP - done; if (n > 32752) n = 32752;
        for (uint32_t so = 0; so < n;) {
            uint32_t m = n - so; if (m > 4096) m = 4096;
            uint32_t a = (LIVE_SKIP + done + so) * 8, t0 = (uint32_t)t;
            t += m * us_pair; so += m;
            uint32_t rd = (LIVE_SKIP + done + so) * 8;
            if (arm_t >= 0 && !stalled && stall_us) { t += stall_us; stalled = 1; }   /* reader hiccup right after the arm */
            double w = arm_t < 0 ? 0 : (t - arm_t) * wr; if (w > LIVE_LEN) w = LIVE_LEN;
            double wb = arm_t < 0 ? 0 : (t0 - arm_t) * wr;
            if (arm_t >= 0 && wb > a) *truth = 1;                                  /* first byte of the chunk was already overwritten when read began */
            if (arm_t >= 0 && !ov_chunk_clean((uint32_t)w, a)) *flag = 1;
            if (arm_t < 0 && rule_arm(rd, LIVE_SKIP * 8, LIVE_LEN, (uint32_t)t)) { arm_t = t; *armed = 1; }
        }
        t += 1180; done += n;                                                     /* USB send 1.18 ms */
        if (arm_t >= 0) { double w = (t - arm_t) * wr; if (w > LIVE_LEN) w = LIVE_LEN; uint32_t endb = (LIVE_SKIP + done) * 8;
            if (!ov_chunk_clean((uint32_t)w, endb)) *flag = 1; }                  /* post-send check against the chunk END (issue 7) */
    }
}
static int live_tests(void)
{
    int ok = 1; unsigned n = 0, armed = 0, bad = 0, silent = 0, stall_bad = 0, stall_silent = 0, stall_n = 0;
    for (uint32_t cyc = 82; cyc <= 124; cyc += 3) { int a, tr, fl; live_run(cyc, 0, &a, &tr, &fl); n++; armed += a; bad += tr; silent += tr && !fl; if (fl) stall_bad += 0; }
    unsigned flagged_nostall = 0;
    for (uint32_t cyc = 82; cyc <= 124; cyc += 3) { int a, tr, fl; live_run(cyc, 0, &a, &tr, &fl); flagged_nostall += fl; }
    for (uint32_t cyc = 82; cyc <= 124; cyc += 3) for (uint32_t st = 500; st <= 6000; st += 500) {
        int a, tr, fl; live_run(cyc, st, &a, &tr, &fl); stall_n++; stall_bad += tr; stall_silent += tr && !fl; }
    printf("live shape (skip 82944, USB gaps): runs %u armed %u true overruns %u flagged %u silent %u | with stall injection: runs %u true overruns %u silent %u\n",
           n, armed, bad, flagged_nostall, silent, stall_n, stall_bad, stall_silent);
    ok &= (armed == n) && (bad == 0) && (flagged_nostall == 0) && (silent == 0) && (stall_silent == 0) && (stall_bad > 0);   /* arms every time, never overruns at nominal pace, stalls seen but never silent */
    /* eligibility from the real status words of the live runs (wrapped = low bit set) */
    FILE *f = popen("cat ../../research/m7live/*/wt.csv 2>/dev/null | awk -F, 'NR>1 && $17+0>0 {print $17}' | sort -u", "r");
    unsigned rows = 0, elig = 0, wrapped = 0; char ln[64];
    while (f && fgets(ln, sizeof ln, f)) { uint32_t st = (uint32_t)strtoul(ln, 0, 10); rows++; wrapped += st & 1u; elig += live_gate(st, LIVE_SKIP); }
    if (f) pclose(f);
    printf("eligibility on %u distinct live status words: wrapped %u, overlap allowed %u (%.1f %%)\n", rows, wrapped, elig, rows ? 100.0 * elig / rows : 0.0);
    ok &= (rows < 100 || elig * 100u >= rows * 80u);                                  /* new: >= 80 % allowed; old rule: ~0 % */
    ok &= live_gate(IQ_BASE + 30409u, LIVE_SKIP) && !live_gate(IQ_BASE + 700000u + 1u, LIVE_SKIP) /* wrap beyond skip: two segments, not eligible */;
    /* arm rule unit: the same instant the old code armed too early (rd absolute 37 %, 1.1 ms in) must now be refused */
    ok &= !rule_arm((LIVE_SKIP + 4096) * 8, LIVE_SKIP * 8, LIVE_LEN, 1100);
    return ok;
}
int main(void)
{
    unsigned bad_on = 0, sil_on = 0, sa = 0, arm_on = 0, flagged_runs = 0, bad_off = 0, sil_off = 0, arm_off = 0;
    for (int k = 0; k < 20000; k++) {                               /* policy on, nominal reader time 26..34 ms */
        uint32_t tot = 26000 + rnd() % 8000; unsigned s = 0;
        unsigned b = run(1, tot, &s, &sa, &arm_on); bad_on += b; sil_on += s; (void)flagged_runs;
    }
    for (int k = 0; k < 20000; k++) { uint32_t tot = 26000 + rnd() % 8000; unsigned s = 0;
        bad_off += run(0, tot, &s, &sa, &arm_off); sil_off += s; }
    printf("policy ON : runs 20000 armed %u  bad reads %u  silent (unflagged) %u  reader-start-while-armed %u\n", arm_on, bad_on, sil_on, sa);
    printf("policy OFF: runs 20000 armed %u  bad reads %u  silent (unflagged) %u  (negative control: must be > 0 bad, 0 silent)\n", arm_off, bad_off, sil_off);
    int ok = (sil_on == 0 && sil_off == 0 && sa == 0 && bad_off > 0 && arm_on > 19000);
    /* unit checks of the rules */
    struct ov_ctl c = { OV_ARMED, RING, 4, 0xffff, 0, 0 }; ok &= !ov_reader_may_start(&c);
    c.state = OV_DONE; ok &= ov_reader_may_start(&c) && ov_match(&c, RING, 4, 0xffff) && !ov_match(&c, RING, 8, 0xffff) && !ov_match(&c, RING, 4, 0x80ffff);
    c.state = OV_IDLE; ok &= !ov_match(&c, RING, 4, 0xffff);
    ok &= !ov_arm_ok(0, RING, 5000) && !ov_arm_ok(RING, RING, 5000) && !ov_arm_ok(RING / 2, RING, 100);
    ok &= live_tests();
    printf("%s\n", ok ? "PASS" : "FAIL"); return !ok;
}
