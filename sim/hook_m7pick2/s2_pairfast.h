/*
 * s2_pairfast.h - fast ring read for the antenna-PAIR path (fix31, hook_m7pick2 cmd 20). NO MMIO.
 *
 * WHAT: same output as pp_fmd_run()/pp_decide() (s2_pairpick.h), byte for byte, but the ring words come
 * from LDM bursts instead of one LDR per sample:
 *   stride 1 (0x0c etc., no hold)  -> fmd_run_fast() (s2_fm_disc_fast.h), LDM8 = 4 samples per request.
 *   stride 2 (0x03 hold, x2 decim) -> pf_run_s2(): 8 pairs = 2 x LDM8 (64 B), the 4 wanted words are
 *      w[OFF], w[OFF+4], x[OFF], x[OFF+4] with OFF = 2*(idx&1)+slot picked IN REGISTER (compile-time
 *      literal, 4 instantiations). No scratch copy: the burst lands in r4-r11, the pick is free.
 * WHY: the ring is uncached SHARERAM; probe (notes/m7-speed-1208.md): LDR 50.1 cyc/request, LDM8 76/request.
 *   stride 1: 50 -> 19 cyc/sample; stride 2: 50 -> 38 cyc/sample (two bursts give 4 samples).
 *   Scratch-then-pick would issue the SAME bursts plus 8 stores + 4 reloads per 4 samples: strictly more.
 * read_mode: 0 = per-sample (pp_fmd_run exactly), 1 = LDM4 (stride 1 only; on stride 2 LDM4x4 = 286 cyc
 *   per 4 samples > 4 x LDR 200, so it runs per-sample and REPORTS mode 0), 2 = LDM8. >2 = per-sample, mode 0.
 * Splitting rule for stride 2 (the host test runs THIS code with the C gather):
 *   have_prev && (idx & 2) == 0 && >= 4 samples left && >= 8 pairs from b = idx & ~3 to the ring end
 *   -> groups; otherwise one per-sample step (idx += 2, wrap as pp_fmd_run).
 * Pre-check: pf_decide() = pp_decide() with the fast runner and the click count read back as 32-bit words
 *   (tmp = g_stream_buf in .bss, uncached: 4096 LDRB ~100k cyc -> 1024 LDR ~25k cyc per slot).
 * SPDX-License-Identifier: MIT
 */
#ifndef S2_PAIRFAST_H
#define S2_PAIRFAST_H
#include "s2_fm_disc_fast.h"
#include "s2_pairpick.h"

/* one per-sample step of pp_fmd_run (stride any), counted as one LDR request */
static inline __attribute__((always_inline))
void pf_one(const volatile uint32_t *src, uint32_t idx, uint32_t slot, int32_t dc_i, int32_t dc_q,
            int32_t *qi, int32_t *qq, int *have_prev, int8_t *d)
{
    uint32_t w = src[2u * idx + slot]; FMD_CNT_LDR();
    if (!*have_prev) {
        *qi = (int32_t)(int16_t)(w & 0xffffu) - dc_i;
        *qq = (int32_t)(int16_t)(w >> 16) - dc_q;
        *have_prev = 1; *d = 0;
    } else {
        *d = (int8_t)fmd_step(qi, qq, w, dc_i, dc_q);
    }
}

/* ng groups of 8 pairs from pair b (b % 4 == 0); OFF = 2*(idx&1)+slot is a literal */
static inline __attribute__((always_inline))
void pf_groups_s2(const volatile uint32_t *src, uint32_t b, uint32_t ng, const uint32_t OFF,
                  int32_t dc_i, int32_t dc_q, int32_t *pqi, int32_t *pqq, int8_t *dst, int dst_aligned)
{
    int32_t qi = *pqi, qq = *pqq;
    const volatile uint32_t *p = src + 2u * b;
    for (uint32_t g = 0; g < ng; g++, p += 16, dst += 4) {
        uint32_t w[8], x[8];
        fmd_ldm8(p, w); FMD_CNT_LDM(8);
        uint32_t v = (uint8_t)fmd_step(&qi, &qq, w[OFF], dc_i, dc_q);
        v |= (uint32_t)(uint8_t)fmd_step(&qi, &qq, w[OFF + 4u], dc_i, dc_q) << 8;
        fmd_ldm8(p + 8, x); FMD_CNT_LDM(8);
        v |= (uint32_t)(uint8_t)fmd_step(&qi, &qq, x[OFF], dc_i, dc_q) << 16;
        v |= (uint32_t)(uint8_t)fmd_step(&qi, &qq, x[OFF + 4u], dc_i, dc_q) << 24;
        if (dst_aligned) {
            typedef uint32_t __attribute__((may_alias)) u32a;
            *(u32a *)(void *)dst = v;
        } else {
            dst[0] = (int8_t)v; dst[1] = (int8_t)(v >> 8); dst[2] = (int8_t)(v >> 16); dst[3] = (int8_t)(v >> 24);
        }
    }
    *pqi = qi; *pqq = qq;
}

/* stride-2 run, same contract as pp_fmd_run(stride 2) */
static __attribute__((noinline)) void pf_run_s2(const volatile uint32_t *src, uint32_t ring_pairs, uint32_t start, uint32_t count,
                             uint32_t slot, int32_t dc_i, int32_t dc_q,
                             int32_t *pi, int32_t *pq, int *have_prev, int8_t *dst)
{
    int32_t qi = *pi, qq = *pq;
    uint32_t idx = start % ring_pairs, k = 0u;
    while (k < count) {
        uint32_t left = count - k, b = idx & ~3u;
        if (*have_prev && (idx & 2u) == 0u && left >= 4u && ring_pairs - b >= 8u) {
            uint32_t ng = (ring_pairs - b) >> 3;
            if (ng > (left >> 2)) ng = left >> 2;
            int al = (((uintptr_t)(dst + k)) & 3u) == 0u;
            switch (((idx & 1u) << 1) | (slot & 1u)) {
            case 0u: pf_groups_s2(src, b, ng, 0u, dc_i, dc_q, &qi, &qq, dst + k, al); break;
            case 1u: pf_groups_s2(src, b, ng, 1u, dc_i, dc_q, &qi, &qq, dst + k, al); break;
            case 2u: pf_groups_s2(src, b, ng, 2u, dc_i, dc_q, &qi, &qq, dst + k, al); break;
            default: pf_groups_s2(src, b, ng, 3u, dc_i, dc_q, &qi, &qq, dst + k, al); break;
            }
            idx += 8u * ng; k += 4u * ng;
            if (idx >= ring_pairs) idx -= ring_pairs;
        } else {
            pf_one(src, idx, slot, dc_i, dc_q, &qi, &qq, have_prev, dst + k);
            idx += 2u;
            if (idx >= ring_pairs) idx -= ring_pairs;
            k++;
        }
    }
    *pi = qi; *pq = qq;
}

/* read mode actually used for a given request mode and stride (reported in the cmd-20 trailer) */
static inline uint32_t pf_mode_used(uint32_t read_mode, uint32_t stride)
{
    if (read_mode > 2u) return 0u;
    if (stride == 2u && read_mode != 2u) return 0u;
    if (stride != 1u && stride != 2u) return 0u;
    return read_mode;
}

/* pp_fmd_run with the fast reader; output identical for every stride/mode */
static __attribute__((noinline)) void pf_fmd_run(const volatile uint32_t *src, uint32_t ring_pairs, uint32_t start, uint32_t count,
                              uint32_t stride, uint32_t slot, int32_t dc_i, int32_t dc_q,
                              int32_t *pi, int32_t *pq, int *have_prev, int8_t *dst, uint32_t read_mode)
{
    uint32_t m = pf_mode_used(read_mode, stride);
    if (stride == 1u && m != 0u) {
        fmd_run_fast(src, ring_pairs, start, count, slot, dc_i, dc_q, pi, pq, have_prev, dst, m);
    } else if (stride == 2u && m == 2u) {
        pf_run_s2(src, ring_pairs, start, count, slot, dc_i, dc_q, pi, pq, have_prev, dst);
    } else {
#ifdef PF_COUNT_SLOW
        PF_COUNT_SLOW(count);
#endif
        pp_fmd_run(src, ring_pairs, start, count, stride, slot, dc_i, dc_q, pi, pq, have_prev, dst);
    }
}

/* |d| > PP_CLICK_THR over n int8 results; 32-bit reads when tmp is word aligned (tmp is uncached .bss) */
static inline uint32_t pf_count_clicks(const int8_t *tmp, uint32_t n)
{
    uint32_t c = 0u, k = 0u;
    if ((((uintptr_t)tmp) & 3u) == 0u) {
        typedef uint32_t __attribute__((may_alias)) u32a;
        const u32a *t = (const u32a *)(const void *)tmp;
        for (; k + 4u <= n; k += 4u) {
            uint32_t v = t[k >> 2];
            for (uint32_t j = 0; j < 4u; j++) {
                int32_t d = (int8_t)(v >> (8u * j)); if (d < 0) d = -d;
                if (d > PP_CLICK_THR) c++;
            }
        }
    }
    for (; k < n; k++) {
        int32_t d = tmp[k]; if (d < 0) d = -d;
        if (d > PP_CLICK_THR) c++;
    }
    return c;
}

/* pp_decide() with the fast reader in the click pre-check; same struct, same decisions */
static inline void pf_decide(const volatile uint32_t *p, uint32_t ring_pairs,
                             uint32_t a_start, uint32_t a_cnt, uint32_t b_start, uint32_t b_cnt,
                             uint32_t mode, uint32_t mask, const uint32_t rms[2], const uint64_t e[4],
                             const int32_t dc[4], int8_t *tmp, struct pp_pick *r, uint32_t read_mode)
{
    r->hold = pp_hold_detect(p, ring_pairs, a_start, a_cnt);
    r->bad[0] = pp_lane_bad(e[0], e[1]);
    r->bad[1] = pp_lane_bad(e[2], e[3]);
    r->clk[0] = 0u; r->clk[1] = 0u; r->mode_used = 0u;
    r->slot = (rms[1] > rms[0]) ? 1u : 0u;
    uint32_t nb = (mask & 1u) + ((mask >> 1) & 1u) + ((mask >> 2) & 1u) + ((mask >> 3) & 1u);
    if (mode == 0u || nb < 2u) return;
    uint32_t stride = r->hold ? 2u : 1u;
    uint32_t s0 = a_start, avail = a_cnt;
    if (b_cnt > a_cnt) { s0 = b_start; avail = b_cnt; }
    uint32_t n = avail / stride;
    if (n > PP_PRE_N) n = PP_PRE_N;
    uint32_t mid = s0 + ((avail - n * stride) / 2u);
    for (uint32_t s = 0; s < 2u; s++) {
        if (r->bad[s]) { r->clk[s] = PP_BAD_CLICKS; continue; }
        if (n < 2u) { r->clk[s] = 0u; continue; }
        int32_t pi = 0, pq = 0; int hp = 0;
        pf_fmd_run(p, ring_pairs, mid, n, stride, s, dc[2u * s], dc[2u * s + 1u], &pi, &pq, &hp, tmp, read_mode);
        r->clk[s] = pf_count_clicks(tmp, n);
    }
    r->mode_used = 1u;
    if (r->clk[0] < r->clk[1]) r->slot = 0u;
    else if (r->clk[1] < r->clk[0]) r->slot = 1u;
}
#endif
