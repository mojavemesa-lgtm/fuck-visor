/*
 * s2_fm_disc_fast2.h - fmd_run_fast2(): same output as fmd_run() / fmd_run_fast() (bit-identical,
 * proven offline by sim/hook_m7pick/fast2_hosttest.c) but computed for 4 samples at a time,
 * stage by stage (products, normalise, divide, polynomial, octant fix-up), so the in-order
 * dual-issue Cortex-M7 can overlap the 4 independent dependency chains (UDIV, MUL, ASR) and the
 * code is compiled at -O2 (the hook is built with -Os). LDM8 gather as in fast.h mode 2.
 * SPDX-License-Identifier: MIT
 */
#ifndef S2_FM_DISC_FAST2_H
#define S2_FM_DISC_FAST2_H
#include "s2_fm_disc_fast.h"

#define FMD2_OPT __attribute__((optimize("O2")))

/* four atan2_q6 at once; y[i], x[i] as in fmd_atan2_q6 (|.| < 2^30); result bytes packed LSB first */
static inline __attribute__((always_inline)) FMD2_OPT
uint32_t fmd2_atan4(const int32_t *y, const int32_t *x)
{
    uint32_t ax[4], ay[4], mn[4], mx[4], a[4], r[4];
    int32_t s[4], t[4];
    uint32_t zero = 0u;
#pragma GCC unroll 4
    for (int i = 0; i < 4; i++) {
        int32_t xi = x[i], yi = y[i];
        ax[i] = (uint32_t)(xi < 0 ? -xi : xi);
        ay[i] = (uint32_t)(yi < 0 ? -yi : yi);
        uint32_t lo = ax[i] < ay[i] ? ax[i] : ay[i];
        uint32_t hi = ax[i] < ay[i] ? ay[i] : ax[i];
        if (hi < 2u) { zero |= 1u << i; hi = 1u; lo = 0u; }          /* no signal -> result 0 (set below) */
        int sh = 16 - __builtin_clz(hi);                              /* bits - 16, as in the original */
        sh = sh > 0 ? sh : 0;
        mn[i] = lo >> sh; mx[i] = hi >> sh;
    }
#pragma GCC unroll 4
    for (int i = 0; i < 4; i++) a[i] = (mn[i] << 15) / mx[i];         /* Q15 0..32768, 1 UDIV */
#pragma GCC unroll 4
    for (int i = 0; i < 4; i++) {
        int32_t ai = (int32_t)a[i];
        s[i] = (ai * ai) >> 15;
        t[i] = ((-1524 * s[i]) >> 15) + 5220;                         /* poly coefficients as fmd_atan2_q6 */
    }
#pragma GCC unroll 4
    for (int i = 0; i < 4; i++) t[i] = ((t[i] * s[i]) >> 15) - 10736;
#pragma GCC unroll 4
    for (int i = 0; i < 4; i++) t[i] = (t[i] * s[i]) >> 15;
    uint32_t out = 0u;
#pragma GCC unroll 4
    for (int i = 0; i < 4; i++) {
        int32_t ai = (int32_t)a[i];
        int32_t q = ai + ((t[i] * ai) >> 15);                         /* atan(a), Q15 rad */
        if (ay[i] > ax[i]) q = 51472 - q;                             /* pi/2 in Q15 */
        if (x[i] < 0)      q = 102944 - q;                            /* pi in Q15 */
        if (y[i] < 0)      q = -q;
        q = (q * FMD_COUNTS_PER_RAD + 16384) >> 15;
        if (q > 127) q = 127;
        if (q < -127) q = -127;
        r[i] = (zero >> i) & 1u ? 0u : (uint32_t)(uint8_t)q;
        out |= r[i] << (8 * i);
    }
    return out;
}

/* groups of 4 pairs, LDM8 reads (read_mode 2 contract of fmd_groups) */
static inline __attribute__((always_inline)) FMD2_OPT
void fmd_groups2(const volatile uint32_t *src, uint32_t idx, uint32_t ng, const uint32_t SLOT,
                 int32_t dc_i, int32_t dc_q, int32_t *pqi, int32_t *pqq, int8_t *dst, int dst_aligned)
{
    int32_t qi = *pqi, qq = *pqq;
    const volatile uint32_t *p = src + 2u * idx;
    for (uint32_t g = 0; g < ng; g++, p += 8, dst += 4) {
        uint32_t w[8];
        fmd_ldm8(p, w);
        int32_t cr[4], dt[4];
#pragma GCC unroll 4
        for (int i = 0; i < 4; i++) {
            uint32_t wi = w[2 * i + SLOT];
            int32_t ci = (int32_t)(int16_t)(wi & 0xffffu) - dc_i;
            int32_t cq = (int32_t)(int16_t)(wi >> 16) - dc_q;
            cr[i] = ((qi * cq) >> 1) - ((qq * ci) >> 1);
            dt[i] = ((qi * ci) >> 1) + ((qq * cq) >> 1);
            qi = ci; qq = cq;
        }
        uint32_t v = fmd2_atan4(cr, dt);
        if (dst_aligned) {
            typedef uint32_t __attribute__((may_alias)) u32a;
            *(u32a *)(void *)dst = v;
        } else {
            dst[0] = (int8_t)v; dst[1] = (int8_t)(v >> 8); dst[2] = (int8_t)(v >> 16); dst[3] = (int8_t)(v >> 24);
        }
    }
    *pqi = qi; *pqq = qq;
}


#define FMD_DEF_SCALAR(NAME, OPT) \
static __attribute__((noinline, optimize(OPT))) \
void NAME(const volatile uint32_t *p, uint32_t ng, uint32_t SLOT, int32_t dc_i, int32_t dc_q, \
          int32_t *pqi, int32_t *pqq, int8_t *dst) \
{ \
    int32_t qi = *pqi, qq = *pqq; \
    for (uint32_t g = 0; g < ng; g++, p += 8, dst += 4) { \
        uint32_t w[8]; fmd_ldm8(p, w); \
        uint32_t v = (uint8_t)fmd_step(&qi, &qq, w[0u + SLOT], dc_i, dc_q); \
        v |= (uint32_t)(uint8_t)fmd_step(&qi, &qq, w[2u + SLOT], dc_i, dc_q) << 8; \
        v |= (uint32_t)(uint8_t)fmd_step(&qi, &qq, w[4u + SLOT], dc_i, dc_q) << 16; \
        v |= (uint32_t)(uint8_t)fmd_step(&qi, &qq, w[6u + SLOT], dc_i, dc_q) << 24; \
        *(uint32_t __attribute__((may_alias)) *)(void *)dst = v; \
    } \
    *pqi = qi; *pqq = qq; \
}
FMD_DEF_SCALAR(fmd_groups_O2, "O2")
FMD_DEF_SCALAR(fmd_groups_O3, "O3")

/* Same contract as fmd_run_fast(); mode 2 uses the 4-way core, everything else falls back to fmd_run_fast. */
static inline void fmd_run_fast2(const volatile uint32_t *src, uint32_t ring_pairs,
                                 uint32_t start, uint32_t count, uint32_t slot,
                                 int32_t dc_i, int32_t dc_q,
                                 int32_t *pi, int32_t *pq, int *have_prev, int8_t *dst,
                                 uint32_t read_mode)
{
    if (read_mode != 2u) {
        fmd_run_fast(src, ring_pairs, start, count, slot, dc_i, dc_q, pi, pq, have_prev, dst, read_mode);
        return;
    }
    int32_t qi = *pi, qq = *pq;
    uint32_t idx = start, k = 0u;
    while (k < count) {
        uint32_t room = ring_pairs - idx, left = count - k;
        if (*have_prev && (idx & 3u) == 0u && room >= 4u && left >= 4u) {
            uint32_t ng = (room < left ? room : left) >> 2;
            int al = (((uintptr_t)(dst + k)) & 3u) == 0u;
            /* live core = scalar -O2 build of the old step (measured 77 vs 91 cyc/sample); 4-way core only for unaligned output */
            if (al) fmd_groups_O2(src + 2u * idx, ng, slot, dc_i, dc_q, &qi, &qq, dst + k);
            else if (slot == 0u) fmd_groups2(src, idx, ng, 0u, dc_i, dc_q, &qi, &qq, dst + k, al);
            else                 fmd_groups2(src, idx, ng, 1u, dc_i, dc_q, &qi, &qq, dst + k, al);
            idx += 4u * ng; k += 4u * ng;
            if (idx >= ring_pairs) idx = 0u;
        } else {
            uint32_t w = src[2u * idx + slot];
            if (++idx >= ring_pairs) idx = 0u;
            if (!*have_prev) {
                qi = (int32_t)(int16_t)(w & 0xffffu) - dc_i;
                qq = (int32_t)(int16_t)(w >> 16) - dc_q;
                *have_prev = 1; dst[k] = 0;
            } else {
                dst[k] = (int8_t)fmd_step(&qi, &qq, w, dc_i, dc_q);
            }
            k++;
        }
    }
    *pi = qi; *pq = qq;
}
#endif
