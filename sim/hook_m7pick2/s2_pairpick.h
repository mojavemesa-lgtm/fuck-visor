/*
 * s2_pairpick.h - pure logic of the "pairpick" FM_DEMOD command (hook_pairpick.c) - NO MMIO.
 *
 * WHAT: (1) hold detect: mask 0x03 ("pair") windows hold every 32-bit word for 2 pair slots, so each
 * chain is really 15.36 MS/s written twice; reading every other pair (stride 2) is an exact x2 decimation.
 * (2) lane health: a chain whose I or Q lane has < 1/16 of the other's energy is bad (0x03 ANT1 Q is dead).
 * (3) click pre-check: demodulate 4096 samples of EACH slot, count |dphi| > 102 counts (1.6 rad) clicks,
 * pick the chain with fewer clicks (bad lane = 0xffff, tie -> higher rms). rms pick = old behaviour.
 * WHY: the rms pick chose the dead-Q ANT1 chain of 0x03 in 454/467 live windows; clicks tell the usable
 * chain apart. Measured facts and the design: notes/pairpick-1208.md (combine-1208.md has the click table).
 * The host test (hosttest.c) includes this SAME file, so what is tested is what runs on the M7.
 * Needs s2_fm_disc.h (fmd_run) included first. Reads go through volatile pointers like the hook.
 * SPDX-License-Identifier: MIT
 */
#ifndef S2_PAIRPICK_H
#define S2_PAIRPICK_H
#include <stdint.h>

#define PP_HOLD_N        64u      /* pair-pairs inspected for hold detect */
#define PP_HOLD_EQ_MIN   60u      /* GUARD: hold parity needs >= 60/64 equal neighbours (measured 100 %) */
#define PP_HOLD_EQ_MAX   8u       /* GUARD: the other parity may have <= 8/64 equal (noise ~0, empty window 64) */
#define PP_PRE_N         4096u    /* output samples per slot in the click pre-check */
#define PP_CLICK_THR     102      /* counts (64/rad): 1.6 rad as combine-1208 */
#define PP_BAD_CLICKS    0xffffu


static inline uint32_t pp_isqrt32(uint32_t x)   /* same body as the hook's isqrt32 (it is defined later in the .c) */
{
    uint32_t r = 0u, bit = 1u << 30;
    while (bit > x) bit >>= 2;
    while (bit != 0u) {
        if (x >= r + bit) { x -= r + bit; r = (r >> 1) + bit; } else { r >>= 1; }
        bit >>= 2;
    }
    return r;
}

/* rms (x10) + DC of both slots + per-lane energies {I0,Q0,I1,Q1} from 1024 strided pairs (as ant4 / daemon
 * process_iq_frame). npairs < 1024: everything 0 (= no signal). */
static inline void pp_measure(const volatile uint32_t *p, uint32_t npairs, int32_t dc[4], uint32_t rms[2], uint64_t le[4])
{
    int32_t sm[4];
    sm[0] = 0; sm[1] = 0; sm[2] = 0; sm[3] = 0;   /* no initializer list: -Os would call memset (no libc here) */
    const uint32_t nm = 1024u;           /* power of two: shifts only, no 64-bit divide (no libgcc) */
    uint32_t stride = npairs / nm;
    if (stride == 0u) stride = 1u;
    uint32_t n = npairs < nm ? 0u : nm;
    for (uint32_t k = 0; k < n; k++) {
        uint32_t w0 = p[2u * k * stride], w1 = p[2u * k * stride + 1u];
        sm[0] += (int16_t)(w0 & 0xffffu); sm[1] += (int16_t)(w0 >> 16);
        sm[2] += (int16_t)(w1 & 0xffffu); sm[3] += (int16_t)(w1 >> 16);
    }
    for (int i = 0; i < 4; i++) dc[i] = sm[i] >> 10;
    uint64_t e0 = 0u, e1 = 0u;
    le[0] = 0u; le[1] = 0u; le[2] = 0u; le[3] = 0u;
    for (uint32_t k = 0; k < n; k++) {
        uint32_t w0 = p[2u * k * stride], w1 = p[2u * k * stride + 1u];
        int32_t a = (int16_t)(w0 & 0xffffu) - dc[0], b = (int16_t)(w0 >> 16) - dc[1];
        int32_t c = (int16_t)(w1 & 0xffffu) - dc[2], d = (int16_t)(w1 >> 16) - dc[3];
        le[0] += (uint32_t)(a * a); le[1] += (uint32_t)(b * b);
        le[2] += (uint32_t)(c * c); le[3] += (uint32_t)(d * d);
        e0 += (uint32_t)(a * a + b * b);
        e1 += (uint32_t)(c * c + d * d);
    }
    uint32_t ms0 = (uint32_t)(e0 >> 10), ms1 = (uint32_t)(e1 >> 10);
    if (ms0 > 40000000u) ms0 = 40000000u;   /* GUARD: as ant4, keeps ms*100 inside u32 */
    if (ms1 > 40000000u) ms1 = 40000000u;
    rms[0] = pp_isqrt32(ms0 * 100u); rms[1] = pp_isqrt32(ms1 * 100u);
}

/* Held-word test of one word (0/1): returns 1 when exactly one neighbour parity is (nearly) all-equal. */
static inline uint32_t pp_word_held(const volatile uint32_t *p, uint32_t ring_pairs, uint32_t start, uint32_t word)
{
    uint32_t eq[2] = { 0u, 0u };
    for (uint32_t par = 0; par < 2u; par++)
        for (uint32_t k = 0; k < PP_HOLD_N; k++) {
            uint32_t j = start + 2u * k + par;
            uint32_t j1 = j + 1u;
            if (j >= ring_pairs) j -= ring_pairs;
            if (j1 >= ring_pairs) j1 -= ring_pairs;
            if (p[2u * j + word] == p[2u * j1 + word]) eq[par]++;
        }
    return (eq[0] >= PP_HOLD_EQ_MIN && eq[1] <= PP_HOLD_EQ_MAX) || (eq[1] >= PP_HOLD_EQ_MIN && eq[0] <= PP_HOLD_EQ_MAX);
}

/* Hold = both words held. `cnt` pairs are available from `start`; fewer than 2*PP_HOLD_N+2 -> no hold. */
static inline uint32_t pp_hold_detect(const volatile uint32_t *p, uint32_t ring_pairs, uint32_t start, uint32_t cnt)
{
    if (cnt < 2u * PP_HOLD_N + 2u) return 0u;
    return pp_word_held(p, ring_pairs, start, 0u) && pp_word_held(p, ring_pairs, start, 1u);
}

/* Same arithmetic as fmd_run, reading every `stride`-th pair (count = OUTPUT samples). stride 1 == fmd_run. */
static inline void pp_fmd_run(const volatile uint32_t *src, uint32_t ring_pairs, uint32_t start, uint32_t count,
                              uint32_t stride, uint32_t slot, int32_t dc_i, int32_t dc_q,
                              int32_t *pi, int32_t *pq, int *have_prev, int8_t *dst)
{
    if (stride == 1u) { fmd_run(src, ring_pairs, start, count, slot, dc_i, dc_q, pi, pq, have_prev, dst); return; }
    int32_t qi = *pi, qq = *pq;
    uint32_t idx = start % ring_pairs;
    for (uint32_t k = 0; k < count; k++) {
        uint32_t w = src[2u * idx + slot];
        int32_t ci = (int32_t)(int16_t)(w & 0xffffu) - dc_i;
        int32_t cq = (int32_t)(int16_t)(w >> 16) - dc_q;
        idx += stride;
        if (idx >= ring_pairs) idx -= ring_pairs;
        if (!*have_prev) { qi = ci; qq = cq; *have_prev = 1; dst[k] = 0; continue; }
        int32_t cross = ((qi * cq) >> 1) - ((qq * ci) >> 1);
        int32_t dot   = ((qi * ci) >> 1) + ((qq * cq) >> 1);
        dst[k] = (int8_t)fmd_atan2_q6(cross, dot);
        qi = ci; qq = cq;
    }
    *pi = qi; *pq = qq;
}

/* Lane health from per-lane energies: bad if min(eI,eQ) < max(eI,eQ)/16 (std ratio < 0.25). */
static inline uint32_t pp_lane_bad(uint64_t e_i, uint64_t e_q)
{
    uint64_t mn = e_i < e_q ? e_i : e_q, mx = e_i < e_q ? e_q : e_i;
    return (mn < (mx >> 4)) ? 1u : 0u;
}

/* Clicks in `n` output samples of one slot starting at `start` (tmp: n bytes of scratch). */
static inline uint32_t pp_click_count(const volatile uint32_t *p, uint32_t ring_pairs, uint32_t start, uint32_t n,
                                      uint32_t stride, uint32_t slot, int32_t dc_i, int32_t dc_q, int8_t *tmp)
{
    int32_t pi = 0, pq = 0; int hp = 0;
    pp_fmd_run(p, ring_pairs, start, n, stride, slot, dc_i, dc_q, &pi, &pq, &hp, tmp);
    uint32_t c = 0u;
    for (uint32_t k = 0; k < n; k++) {
        int32_t d = tmp[k]; if (d < 0) d = -d;
        if (d > PP_CLICK_THR) c++;
    }
    return c;
}

struct pp_pick {
    uint32_t slot, hold, mode_used;
    uint32_t bad[2], clk[2];
};

/* The whole decision. rms[]: 10x rms per slot; e[4] = lane energies {I0,Q0,I1,Q1} of the 1024-pair pass;
 * dc[4] as hook; seg A = [a_start, +a_cnt), seg B = [b_start, +b_cnt) in pairs (A may be the only one);
 * mode 0 = rms pick (fix26 exact), 1 = click pick, 2 = reserved (answers as 1, reports mode_used 1).
 * mask = capture chain mask; the pre-check runs only for >= 2 mask bits (else mode_used = 0).
 * tmp: >= PP_PRE_N bytes. Output sample counts of the segments are decided by the caller from r->hold. */
static inline void pp_decide(const volatile uint32_t *p, uint32_t ring_pairs,
                             uint32_t a_start, uint32_t a_cnt, uint32_t b_start, uint32_t b_cnt,
                             uint32_t mode, uint32_t mask, const uint32_t rms[2], const uint64_t e[4],
                             const int32_t dc[4], int8_t *tmp, struct pp_pick *r)
{
    r->hold = pp_hold_detect(p, ring_pairs, a_start, a_cnt);
    r->bad[0] = pp_lane_bad(e[0], e[1]);
    r->bad[1] = pp_lane_bad(e[2], e[3]);
    r->clk[0] = 0u; r->clk[1] = 0u; r->mode_used = 0u;
    r->slot = (rms[1] > rms[0]) ? 1u : 0u;
    uint32_t nb = (mask & 1u) + ((mask >> 1) & 1u) + ((mask >> 2) & 1u) + ((mask >> 3) & 1u);
    if (mode == 0u || nb < 2u) return;
    uint32_t stride = r->hold ? 2u : 1u;
    /* use the longer segment (A is the longer one unless the ring wrapped near its end) */
    uint32_t s0 = a_start, avail = a_cnt;
    if (b_cnt > a_cnt) { s0 = b_start; avail = b_cnt; }
    uint32_t n = avail / stride;
    if (n > PP_PRE_N) n = PP_PRE_N;
    uint32_t mid = s0 + ((avail - n * stride) / 2u);
    for (uint32_t s = 0; s < 2u; s++) {
        if (r->bad[s]) { r->clk[s] = PP_BAD_CLICKS; continue; }
        if (n < 2u) { r->clk[s] = 0u; continue; }
        r->clk[s] = pp_click_count(p, ring_pairs, mid, n, stride, s, dc[2u * s], dc[2u * s + 1u], tmp);
    }
    r->mode_used = 1u;
    if (r->clk[0] < r->clk[1]) r->slot = 0u;
    else if (r->clk[1] < r->clk[0]) r->slot = 1u;
    /* tie: keep the higher-rms slot chosen above */
}
#endif
