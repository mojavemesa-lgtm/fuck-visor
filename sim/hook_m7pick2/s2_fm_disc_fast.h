/*
 * s2_fm_disc_fast.h - fmd_run_fast(): same output as fmd_run() (s2_fm_disc.h) but
 * the ring words are fetched with LDM bursts (mode 1: 2 x LDM 4 regs per 4 samples,
 * mode 2: 1 x LDM 8 regs per 4 samples) and the int8 results are stored 4 at a time.
 * Reason: the ring is Normal NON-cacheable (MPU R12); a single LDR costs one full
 * bus round trip (~150 ns measured by argument, see notes/m7-speed-1208.md), an LDM
 * burst is one request for 16/32 bytes.
 * SPDX-License-Identifier: MIT
 *
 * Splitting rule (the host test uses the SAME code, only the gather differs):
 *   - first sample of a segment (have_prev == 0)            -> per-sample path
 *   - pair index not a multiple of 4 (32-byte aligned run)   -> per-sample path (head)
 *   - fewer than 4 pairs left in the request or before the ring wrap -> per-sample (tail/wrap)
 *   - otherwise groups of 4 pairs (8 words = 32 B, 4 samples of the chosen slot).
 * Arithmetic is exactly fmd_run's: fmd_atan2_q6, >>1 on every product, DC first.
 */
#ifndef S2_FM_DISC_FAST_H
#define S2_FM_DISC_FAST_H
#include "s2_fm_disc.h"

/* request counters for the host test / qemu harness (fix31); empty on the M7 build */
#ifndef FMD_CNT_LDR
#define FMD_CNT_LDR()   do { } while (0)
#define FMD_CNT_LDM(n)  do { } while (0)
#endif

#ifdef FMD_HOST_GATHER
/* host: plain C equivalent of the LDM runs (same words, same order) */
static inline void fmd_ldm4(const volatile uint32_t *p, uint32_t *o)
{ o[0] = p[0]; o[1] = p[1]; o[2] = p[2]; o[3] = p[3]; }
static inline void fmd_ldm8(const volatile uint32_t *p, uint32_t *o)
{ for (int i = 0; i < 8; i++) o[i] = p[i]; }
#else
/* Thumb-2 LDMIA, base not written back; early-clobber so the base is not an output reg.
 * GUARD: p must be word aligned (here always 32-byte aligned: pair index % 4 == 0). */
/* The register list of LDM must be ascending, so the outputs are pinned to r4..r11. */
static inline __attribute__((always_inline))
void fmd_ldm4(const volatile uint32_t *p, uint32_t *o)
{
    register uint32_t a __asm__("r4"), b __asm__("r5"), c __asm__("r6"), d __asm__("r7");
    __asm__ volatile("ldmia %4, {%0, %1, %2, %3}"
                     : "=&r"(a), "=&r"(b), "=&r"(c), "=&r"(d) : "r"(p) : "memory");
    o[0] = a; o[1] = b; o[2] = c; o[3] = d;
}
static inline __attribute__((always_inline))
void fmd_ldm8(const volatile uint32_t *p, uint32_t *o)
{
    register uint32_t a __asm__("r4"), b __asm__("r5"), c __asm__("r6"), d __asm__("r7"),
                      e __asm__("r8"), f __asm__("r9"), g __asm__("r10"), h __asm__("r11");
    __asm__ volatile("ldmia %8, {%0, %1, %2, %3, %4, %5, %6, %7}"
                     : "=&r"(a), "=&r"(b), "=&r"(c), "=&r"(d),
                       "=&r"(e), "=&r"(f), "=&r"(g), "=&r"(h) : "r"(p) : "memory");
    o[0] = a; o[1] = b; o[2] = c; o[3] = d; o[4] = e; o[5] = f; o[6] = g; o[7] = h;
}
#endif

/* one demodulated sample from word w; state qi/qq = previous DC-removed sample */
static inline __attribute__((always_inline))
int32_t fmd_step(int32_t *qi, int32_t *qq, uint32_t w, int32_t dc_i, int32_t dc_q)
{
    int32_t ci = (int32_t)(int16_t)(w & 0xffffu) - dc_i;
    int32_t cq = (int32_t)(int16_t)(w >> 16) - dc_q;
    int32_t cross = ((*qi * cq) >> 1) - ((*qq * ci) >> 1);
    int32_t dot   = ((*qi * ci) >> 1) + ((*qq * cq) >> 1);
    *qi = ci; *qq = cq;
    return fmd_atan2_q6(cross, dot);
}

/* groups of 4 pairs: SLOT and MODE are compile-time constants (always_inline + literal) */
static inline __attribute__((always_inline))
void fmd_groups(const volatile uint32_t *src, uint32_t idx, uint32_t ng,
                const uint32_t SLOT, const uint32_t MODE,
                int32_t dc_i, int32_t dc_q, int32_t *pqi, int32_t *pqq,
                int8_t *dst, int dst_aligned)
{
    int32_t qi = *pqi, qq = *pqq;
    const volatile uint32_t *p = src + 2u * idx;
    for (uint32_t g = 0; g < ng; g++, p += 8, dst += 4) {
        uint32_t w[8];
        if (MODE == 2u) { fmd_ldm8(p, w); FMD_CNT_LDM(8); }
        else { fmd_ldm4(p, w); fmd_ldm4(p + 4, w + 4); FMD_CNT_LDM(4); FMD_CNT_LDM(4); }
        /* result bytes are merged into v right after each step: one live register instead of four */
        uint32_t v = (uint8_t)fmd_step(&qi, &qq, w[0u + SLOT], dc_i, dc_q);
        v |= (uint32_t)(uint8_t)fmd_step(&qi, &qq, w[2u + SLOT], dc_i, dc_q) << 8;
        v |= (uint32_t)(uint8_t)fmd_step(&qi, &qq, w[4u + SLOT], dc_i, dc_q) << 16;
        v |= (uint32_t)(uint8_t)fmd_step(&qi, &qq, w[6u + SLOT], dc_i, dc_q) << 24;
        if (dst_aligned) {
            typedef uint32_t __attribute__((may_alias)) u32a;
            *(u32a *)(void *)dst = v;                 /* one 32-bit store for 4 samples */
        } else {
            dst[0] = (int8_t)v; dst[1] = (int8_t)(v >> 8); dst[2] = (int8_t)(v >> 16); dst[3] = (int8_t)(v >> 24);
        }
    }
    *pqi = qi; *pqq = qq;
}

/* Same contract as fmd_run(); read_mode 0 = fmd_run itself, 1 = LDM4, 2 = LDM8.
 * GUARD: read_mode > 2 is treated as 0 by the caller (hook reports mode_used). */
static inline void fmd_run_fast(const volatile uint32_t *src, uint32_t ring_pairs,
                                uint32_t start, uint32_t count, uint32_t slot,
                                int32_t dc_i, int32_t dc_q,
                                int32_t *pi, int32_t *pq, int *have_prev, int8_t *dst,
                                uint32_t read_mode)
{
    if (read_mode == 0u || read_mode > 2u) {
        fmd_run(src, ring_pairs, start, count, slot, dc_i, dc_q, pi, pq, have_prev, dst);
        return;
    }
    int32_t qi = *pi, qq = *pq;
    uint32_t idx = start, k = 0u;
    while (k < count) {
        uint32_t room = ring_pairs - idx, left = count - k;
        if (*have_prev && (idx & 3u) == 0u && room >= 4u && left >= 4u) {
            uint32_t ng = (room < left ? room : left) >> 2;
            int al = (((uintptr_t)(dst + k)) & 3u) == 0u;
            if (slot == 0u) {
                if (read_mode == 2u) fmd_groups(src, idx, ng, 0u, 2u, dc_i, dc_q, &qi, &qq, dst + k, al);
                else                 fmd_groups(src, idx, ng, 0u, 1u, dc_i, dc_q, &qi, &qq, dst + k, al);
            } else {
                if (read_mode == 2u) fmd_groups(src, idx, ng, 1u, 2u, dc_i, dc_q, &qi, &qq, dst + k, al);
                else                 fmd_groups(src, idx, ng, 1u, 1u, dc_i, dc_q, &qi, &qq, dst + k, al);
            }
            idx += 4u * ng; k += 4u * ng;
            if (idx >= ring_pairs) idx = 0u;
        } else {                                      /* head / tail / wrap / first sample */
            uint32_t w = src[2u * idx + slot]; FMD_CNT_LDR();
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

/* Credit: idea and CMD_FM_DEMOD command numbers from SlayMedia/OpenDJI feat/sdr-safety-guards (MIT; upstream (c) 2026 LAP87); code is ours. See CREDITS.md. */
