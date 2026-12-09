/* SPDX-License-Identifier: MIT
 * s2_cs_demod.h - cheap FM discriminator for the continuous-ring hook (ARM Thumb-2 only; Cortex-M7 DSP instructions).
 * fms_block_pa (even lane) is SlayMedia/OpenDJI feat/fms-continuous-stream, sdr/fm_sin_stream.h (commit 5e6e56d..fee0426),
 * Copyright (c) 2026 LAP87, MIT. The odd-lane copy (fms_block_pa_odd) is ours: the same code with the lane registers
 * r5 r7 r9 r11 instead of r4 r6 r8 r10 (the 8-word LDM is unchanged). fms_gain/fms_pa_shift are theirs, odd lane reads p[k*8+1].
 * Per quad (8 words = 4 input samples, lane words x0..x3) two output bytes q = 127*c/(|c|+d) (see research/continuous-ring-port-1209.md):
 *   r0 = src (32-byte aligned ring address), r1 = quads, r2 = dst (2 bytes per quad), r3 = &state{prev lane word, sh}. */
#ifndef S2_CS_DEMOD_H
#define S2_CS_DEMOD_H
#include <stdint.h>
__attribute__((naked, noinline))
static void fms_block_pa(const uint32_t *src, uint32_t quads, int8_t *dst, uint32_t *state)
{
    __asm__ volatile(
        "push   {r4-r11, lr}\n"
        "push   {r3}\n"                /* state ptr */
        "ldr    r12, [r3, #4]\n"       /* r12 = sh */
        "ldr    r3, [r3, #0]\n"        /* r3 = prev */
        "1:\n"
        "ldmia  r0!, {r4-r11}\n"       /* lane0: r4 r6 r8 r10 */
        "smusdx r5, r3, r4\n"
        "smlsdx r5, r4, r6, r5\n"      /* c */
        "smuad  r7, r3, r4\n"
        "smlad  r7, r4, r6, r7\n"      /* d */
        "bic    r7, r7, r7, asr #31\n" /* d = max(d, 0) */
        "eor    lr, r5, r5, asr #31\n"
        "sub    lr, lr, r5, asr #31\n" /* |c| */
        "add    lr, lr, r7\n"
        "lsr    lr, lr, r12\n"
        "add    lr, lr, #1\n"
        "asr    r5, r5, r12\n"
        "rsb    r5, r5, r5, lsl #7\n"  /* 127 * c */
        "sdiv   r5, r5, lr\n"
        "smusdx r9, r6, r8\n"
        "smlsdx r9, r8, r10, r9\n"
        "smuad  r11, r6, r8\n"
        "smlad  r11, r8, r10, r11\n"
        "bic    r11, r11, r11, asr #31\n"
        "eor    lr, r9, r9, asr #31\n"
        "sub    lr, lr, r9, asr #31\n"
        "add    lr, lr, r11\n"
        "lsr    lr, lr, r12\n"
        "add    lr, lr, #1\n"
        "asr    r9, r9, r12\n"
        "rsb    r9, r9, r9, lsl #7\n"
        "sdiv   r9, r9, lr\n"
        "mov    r3, r10\n"
        "strb   r5, [r2], #1\n"
        "strb   r9, [r2], #1\n"
        "subs   r1, r1, #1\n"
        "bne    1b\n"
        "pop    {r12}\n"
        "str    r3, [r12, #0]\n"
        "pop    {r4-r11, pc}\n");
    (void)src; (void)quads; (void)dst; (void)state;
}
__attribute__((naked, noinline))
static void fms_block_pa_odd(const uint32_t *src, uint32_t quads, int8_t *dst, uint32_t *state)
{
    __asm__ volatile(
        "push   {r4-r11, lr}\n"
        "push   {r3}\n"
        "ldr    r12, [r3, #4]\n"
        "ldr    r3, [r3, #0]\n"
        "1:\n"
        "ldmia  r0!, {r4-r11}\n"       /* lane1: r5 r7 r9 r11 (r4 r6 r8 r10 are free here) */
        "smusdx r4, r3, r5\n"
        "smlsdx r4, r5, r7, r4\n"      /* c */
        "smuad  r6, r3, r5\n"
        "smlad  r6, r5, r7, r6\n"      /* d */
        "bic    r6, r6, r6, asr #31\n"
        "eor    lr, r4, r4, asr #31\n"
        "sub    lr, lr, r4, asr #31\n"
        "add    lr, lr, r6\n"
        "lsr    lr, lr, r12\n"
        "add    lr, lr, #1\n"
        "asr    r4, r4, r12\n"
        "rsb    r4, r4, r4, lsl #7\n"
        "sdiv   r4, r4, lr\n"
        "smusdx r8, r7, r9\n"
        "smlsdx r8, r9, r11, r8\n"
        "smuad  r10, r7, r9\n"
        "smlad  r10, r9, r11, r10\n"
        "bic    r10, r10, r10, asr #31\n"
        "eor    lr, r8, r8, asr #31\n"
        "sub    lr, lr, r8, asr #31\n"
        "add    lr, lr, r10\n"
        "lsr    lr, lr, r12\n"
        "add    lr, lr, #1\n"
        "asr    r8, r8, r12\n"
        "rsb    r8, r8, r8, lsl #7\n"
        "sdiv   r8, r8, lr\n"
        "mov    r3, r11\n"
        "strb   r4, [r2], #1\n"
        "strb   r8, [r2], #1\n"
        "subs   r1, r1, #1\n"
        "bne    1b\n"
        "pop    {r12}\n"
        "str    r3, [r12, #0]\n"
        "pop    {r4-r11, pc}\n");
    (void)src; (void)quads; (void)dst; (void)state;
}
/* shift so that (|c|+d) >> sh stays in [2^13, 2^14) (theirs, fms_pa_shift) */
static inline uint32_t fms_pa_shift(uint32_t e)
{
    uint32_t msb = 31u - (uint32_t)__builtin_clz(e | 1u);
    return (msb + 1u > 13u) ? msb + 1u - 13u : 0u;
}
/* mean |x|^2 over up to 32 lane samples of a block (theirs, fms_gain energy part; lane 1 reads word k*8+1) */
static inline uint32_t fms_energy(const volatile uint32_t *p, uint32_t quads, uint32_t lane)
{
    uint32_t step = quads / 32u; if (step == 0u) step = 1u;
    uint32_t e = 0u, n = 0u;
    for (uint32_t k = 0; k < quads && n < 32u; k += step, n++) {
        uint32_t w = p[k * 8u + lane];
        int32_t i = (int16_t)(w & 0xffffu), q = (int16_t)(w >> 16);
        e += ((uint32_t)(i * i) + (uint32_t)(q * q)) >> 5;
    }
    if (n < 32u && n > 0u) e = (e * 32u) / n;
    return e;
}
#endif
