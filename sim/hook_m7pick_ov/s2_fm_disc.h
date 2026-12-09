/*
 * s2_fm_disc.h - integer FM discriminator for the Sparrow2 AP Cortex-M7 hook.
 *
 * Original idea and command numbers (CMD_FM_DEMOD) come from SlayMedia/OpenDJI,
 * branch feat/sdr-safety-guards, commits 6e7d941 / 7f7c9fd (MIT, upstream PR #11).
 * This file is a rewrite: true angle (not sin), Q15 fixed point, host-testable.
 * SPDX-License-Identifier: MIT
 *
 * Output unit: FMD_COUNTS_PER_RAD (64) int8 counts per radian of phase step per
 * input sample (127 = 1.98 rad = 4.8 MHz at 15.36 MSPS). The daemon side
 * (fm_cvbs_process_bb8) divides by the same constant, so its level equals the
 * float atan2 path of fm_cvbs_process_i16_strided().
 * The polynomial is the one of fast_atan2f() in fm_cvbs_demod.c (error < 0.004 rad).
 * No libgcc needed: only 32-bit multiply/divide (hardware sdiv on Cortex-M7).
 */
#ifndef S2_FM_DISC_H
#define S2_FM_DISC_H
#include <stdint.h>

#define FMD_COUNTS_PER_RAD 64

/* atan2(y, x) in radians * 64, rounded, clipped to [-127, 127]. y, x: |.| < 2^30. */
static inline int32_t fmd_atan2_q6(int32_t y, int32_t x)
{
    uint32_t ax = (uint32_t)(x < 0 ? -x : x);
    uint32_t ay = (uint32_t)(y < 0 ? -y : y);
    uint32_t mn = ax < ay ? ax : ay;
    uint32_t mx = ax < ay ? ay : ax;
    if (mx < 2u) return 0;                         /* no signal: no phase step */
    int bits = 32 - __builtin_clz(mx);
    if (bits > 16) { mn >>= (bits - 16); mx >>= (bits - 16); }
    int32_t a = (int32_t)((mn << 15) / mx);        /* Q15, 0..32768 */
    int32_t s = (a * a) >> 15;
    int32_t t = ((-1524 * s) >> 15) + 5220;        /* -0.0465, 0.1593 */
    t = ((t * s) >> 15) - 10736;                   /* -0.3276 */
    t = (t * s) >> 15;
    int32_t r = a + ((t * a) >> 15);               /* atan(a), Q15 rad, <= 25736 */
    if (ay > ax) r = 51472 - r;                    /* pi/2 */
    if (x < 0)   r = 102944 - r;                   /* pi */
    if (y < 0)   r = -r;
    r = (r * FMD_COUNTS_PER_RAD + 16384) >> 15;
    if (r > 127) r = 127;
    if (r < -127) r = -127;
    return r;
}

/* Demodulate `count` consecutive samples of one slot (word `slot` of every
 * 8-byte pair, ring wraps at ring_pairs) starting at pair index `start`.
 * dc_i/dc_q are subtracted first. pi and pq carry the previous sample; when
 * *have_prev == 0 the first output is 0 and the state is primed from it
 * (segment start, nothing to differentiate against). */
static inline void fmd_run(const volatile uint32_t *src, uint32_t ring_pairs,
                           uint32_t start, uint32_t count, uint32_t slot,
                           int32_t dc_i, int32_t dc_q,
                           int32_t *pi, int32_t *pq, int *have_prev, int8_t *dst)
{
    int32_t qi = *pi, qq = *pq;
    uint32_t idx = start;
    for (uint32_t k = 0; k < count; k++) {
        uint32_t w = src[2u * idx + slot];
        int32_t ci = (int32_t)(int16_t)(w & 0xffffu) - dc_i;
        int32_t cq = (int32_t)(int16_t)(w >> 16) - dc_q;
        if (++idx >= ring_pairs) idx = 0u;
        if (!*have_prev) { qi = ci; qq = cq; *have_prev = 1; dst[k] = 0; continue; }
        int32_t cross = ((qi * cq) >> 1) - ((qq * ci) >> 1);   /* >>1: no s32 overflow */
        int32_t dot   = ((qi * ci) >> 1) + ((qq * cq) >> 1);
        dst[k] = (int8_t)fmd_atan2_q6(cross, dot);
        qi = ci; qq = cq;
    }
    *pi = qi; *pq = qq;
}
#endif

/* Credit: idea and CMD_FM_DEMOD command numbers from SlayMedia/OpenDJI feat/sdr-safety-guards (MIT; upstream (c) 2026 LAP87); code is ours. See CREDITS.md. */
