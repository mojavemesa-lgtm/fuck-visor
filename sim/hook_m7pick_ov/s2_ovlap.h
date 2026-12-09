/* s2_ovlap.h - hand-off logic for "capture field N+1 while the M7 still demods field N" (variant m7pick-ov).
 * Pure integer logic, no hardware access: the hook and the host test (ovlap_hosttest.c) include the same code.
 * One ring, no second buffer (no proven-free second 1.9 MB region: research/m7-overlap-design-1209.md). The DMA of
 * field N+1 is armed while the M7 still reads the END part of field N; the writer starts at offset 0 and the reader
 * is ahead of it and finishes first.
 * Idea of reading behind a DMA write pointer: AnalG3N s2_ap_hook.c warm-DMA ring (LAP87/AnalG3N, MIT, see CREDITS.md);
 * this file is a new, smaller rewrite (no warm-DMA tune/stop dance, no fw1400-only patch words).
 * SPDX-License-Identifier: MIT */
#ifndef S2_OVLAP_H
#define S2_OVLAP_H
#include <stdint.h>

#define OV_IDLE    0u   /* nothing armed: the ring belongs to the reader (or nobody) */
#define OV_ARMED   1u   /* DMA is writing field N+1 into the ring from offset 0 */
#define OV_DONE    2u   /* DMA frozen, field N+1 complete, waiting for the next request */

/* GUARD: physical constant, not a limit: one ring = 245,760 pairs at 15.36 MS/s = 16.0 ms (fps-budget-1209.md), 2026-12-09 */
#define OV_T_CAP_US   16000u
/* GUARD: margin = ring/16 = ~1 ms of writer travel; the reader checks every ~0.6 ms and the check REPORTS (trailer
 * overrun bit) when the margin is not enough, so a wrong margin shows up instead of hiding, 2026-12-09 */
#define OV_SAFE_DEN   16u

struct ov_ctl {
    uint32_t state;        /* OV_* */
    uint32_t len;          /* ring length in bytes the DMA was armed with */
    uint32_t ant;          /* chain mask the DMA was armed with */
    uint32_t sf_arg;       /* request flags the DMA was armed with */
    uint32_t st;           /* capture result as run_iq_capture_once (st | 1 = wrapped) */
    uint32_t overrun;      /* sticky until reported: a reader chunk was read after the writer passed it */
};

/* May the next capture be armed now? rd = offset of the next unread ring byte (non-wrapped field), elapsed_us = reader
 * time since it started consuming, len = ring bytes. Pace = rd/elapsed (includes USB sends), derated by 7/8.
 * Predicted rest R = (len-rd)/pace*8/7 must end before the writer could get within len/16 of the reader's end:
 * R <= T_CAP*15/16. Needs real progress first (rd >= len/4, elapsed >= 1 ms). */
static inline int ov_arm_ok(uint32_t rd, uint32_t len, uint32_t elapsed_us)
{
    if (len == 0u || rd >= len || elapsed_us < 1000u || rd < len / 4u) return 0;
    /* R <= L  <=>  (len-rd)*elapsed*8 <= L*rd*7 (multiplies only: the M7 build has no 64-bit divide helper) */
    uint64_t lim = (uint64_t)OV_T_CAP_US * (OV_SAFE_DEN - 1u) / OV_SAFE_DEN;   /* constant, folded at compile time */
    return (uint64_t)(len - rd) * elapsed_us * 8u <= lim * rd * 7u;
}
/* W = bytes [0,W) of the ring already overwritten by field N+1. A reader chunk that STARTED at byte a_start (read since
 * the previous check) is clean only if W <= a_start. */
static inline int ov_chunk_clean(uint32_t w, uint32_t a_start) { return w <= a_start; }
/* fix round 1 (review 951e498): call-site rules live here so the host test runs the SAME code as the hook.
 * Arm rule for a reader that starts at ring byte a_start_b (= skip_pairs*8) and has read up to absolute ring byte rd_b:
 * pace must be measured from where the demod started, so both offsets are made relative to a_start_b (issue 1). */
static inline int ov_arm_rel(uint32_t rd_b, uint32_t a_start_b, uint32_t len, uint32_t elapsed_us)
{
    if (rd_b < a_start_b || len <= a_start_b) return 0;
    return ov_arm_ok(rd_b - a_start_b, len - a_start_b, elapsed_us);
}
/* Eligibility for overlap on this field. A wrapped capture is fine (issue 2: 99.6 % of live fields wrap): the reader range
 * [skip,len) is in time order whenever wrap < skip, i.e. one segment (b_cnt == 0) starting at skip. */
static inline int ov_eligible(uint32_t hint, uint32_t dwt_ok, uint32_t b_cnt, uint32_t npairs, uint32_t cap_bytes,
                              uint32_t ov_cap_bytes, uint32_t sf_arg, uint32_t a_start, uint32_t skip_pairs)
{
    return hint != 0u && dwt_ok && b_cnt == 0u && npairs * 8u == ov_cap_bytes && cap_bytes == ov_cap_bytes
           && sf_arg == 0xffffu && a_start == skip_pairs;
}
/* Is the armed capture usable by a request with these parameters? Otherwise discard and capture serially. */
static inline int ov_match(const struct ov_ctl *c, uint32_t len, uint32_t ant, uint32_t sf_arg)
{ return c->state != OV_IDLE && c->len == len && c->ant == ant && c->sf_arg == sf_arg; }
/* The reader may start on a field only when the writer is frozen (OV_DONE) or the ring is idle. */
static inline int ov_reader_may_start(const struct ov_ctl *c) { return c->state != OV_ARMED; }
#endif
