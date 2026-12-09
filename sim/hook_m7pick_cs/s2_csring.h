/* SPDX-License-Identifier: MIT
 * s2_csring.h - continuous RX ring follower rules (portable C: the hook and the host test include this same file).
 * Ring-follow rules adapted from SlayMedia/OpenDJI feat/fms-continuous-stream, sdr/fm_sin_stream.h
 * (commit 5e6e56d / 238fa05 / fee0426), Copyright (c) 2026 LAP87, MIT. Our port: windows instead of 0.5 s bursts, our own
 * request/reply wire (cmd 18), retry-on-lap instead of gap markers. See research/continuous-ring-port-1209.md.
 *
 * Model: the RX DMA ring is armed once and keeps writing (wr pointer wraps every ring_b bytes, 16 ms). A window is the
 * LATEST win_b bytes before the writer; the reader (M7 discriminator, faster than the writer) walks it in blocks and
 * checks after every block that the writer has not lapped it (avail > 3/4 ring, their rule). A lap restarts the window.
 */
#ifndef S2_CSRING_H
#define S2_CSRING_H
#include <stdint.h>

#define CS_BLOCK_QUADS   2048u    /* quads (32 B = 4 samples) per block, their fm_sin_stream.h block size */
#define CS_LAP_NUM       3u       /* lap rule: avail > ring*3/4 (their fm_sin_stream.h:282) */
#define CS_LAP_DEN       4u
#define CS_WR_B_PER_US   128u     /* writer rate bound used for the elapsed-time gap estimate (real 122.88 B/us; rounded up = conservative) */
#define CS_LEAD_B        0x1000u  /* OBSOLETE since try6 (start is AT the writer now; kept so old tools build) - was: start this far behind the writer so the first block is complete in RAM (4 KiB, ours) */
/* GUARD: CS_MAX_LAPS = window restarts allowed before the window is reported CS_LAPPED; a firmware task must never loop forever; reported in stats, 2026-12-09 */
#define CS_MAX_LAPS      3u       /* OBSOLETE since try6, replaced by CS_LAP_GIVEUP below (GUARD: unused) */
/* GUARD: CS_STALL_MAX = idle ticks (writer pointer out of range / no data) before CS_NOPROGRESS; their loop breaks at 500/2000 polls; reported, 2026-12-09 */
#define CS_STALL_MAX     250u     /* GUARD: step7 existing limit raised 40 -> 250 ticks (~250 ms, longer than one ~180 ms radio gain step); SlayMedia fm_sin_stream.h:276 waits 500; still reports CS_NOPROGRESS; 2026-12-09 */
/* GUARD: CS_DEAD_POLLS = identical write pointer on this many consecutive polls = ring stopped (their rx_ring=dead idea, fee0426); reported as CS_DEAD, 2026-12-09 */
#define CS_DEAD_POLLS    250u     /* GUARD: step7 existing limit raised 8 -> 250 polls (1 ms each): frozen pointer longer than one ~180 ms radio gain step = ring really stopped (CS_DEAD); SlayMedia fm_sin_stream.h:292 waits 2000 polls; shorter freezes are pauses (CS_PAUSE_POLLS); 2026-12-09 */
#define CS_PAUSE_POLLS   4u       /* step7: pointer frozen >= 4 polls (~4 ms) and then moving again = the radio paused: restart the window at the writer (gap-free), no dead, no re-arm; counted in st->pauses */
#define CS_IDLE_MAX      300u     /* GUARD: step7 existing limit (was CS_STALL_MAX*4 = 160) idle polls before CS_NOPROGRESS; kept above CS_DEAD_POLLS so a frozen writer reports dead first; 2026-12-09 */
#define CS_DEAD_MIN_QUADS 64u   /* a block of >= 2 KiB (>= 16 us of writer time) must be followed by a moved pointer; smaller reads do not count */

enum { CS_OK = 0, CS_LAPPED = 1, CS_NOPROGRESS = 2, CS_DEAD = 3, CS_BADARG = 4 };

struct cs_ops {
    uint32_t (*wr_off)(void *ctx);            /* writer offset in bytes inside the ring (0..ring_b-1), or 0xffffffff if the pointer is out of range */
    void     (*delay)(void *ctx);             /* sleep one tick */
    void     (*reset)(void *ctx);             /* window (re)start: discriminator state must be re-primed */
    void     (*block)(void *ctx, uint32_t rd_off, uint32_t quads);   /* demod `quads` quads at ring byte rd_off (never crosses ring end) */
    void *ctx;
    /* BUG FIX 3 (cs_hosttest stalls case): optional free-running microsecond clock (wraps ok). The write pointer alone cannot see a
     * stall that lets the writer pass MORE than one ring length (pointer aliases mod ring): the oldest byte then looks young.
     * With a clock the gap is estimated as pointer gap + elapsed * writer rate. NULL = pointer-only rule (known blind spot: a
     * stall > ~4 ms inside one block read, ring 2 MiB). */
    uint32_t (*now_us)(void *ctx);
};
struct cs_stats { uint32_t laps, blocks, polls_idle, restarts, pauses;
                  uint32_t wr_first, wr_last, us_first, us_last; };   /* try3: window-start / window-end writer offset (bytes) and clock (us), for the self-report */

static inline uint32_t cs_avail(uint32_t wr, uint32_t rd, uint32_t ring_b) { return wr >= rd ? wr - rd : ring_b - rd + wr; }
static inline int cs_lapped(uint32_t avail, uint32_t ring_b) { return (uint64_t)avail * CS_LAP_DEN > (uint64_t)ring_b * CS_LAP_NUM; }
/* try6 start rule (SlayMedia fm_sin_stream.h:261-263): the read starts AT the writer pointer and follows it forward; nothing behind
 * the writer is read. The window therefore takes >= win_b / writer-rate to collect (10.6 ms for 1.3 MB) and cannot be behind at start. */
static inline uint32_t cs_start_off(uint32_t wr, uint32_t ring_b) { (void)ring_b; return wr & ~31u; }
/* try6 lap rule (fm_sin_stream.h:277-283): reader jumps forward to ring/4 behind the writer and keeps going (no LAPPED return, no backoff) */
static inline uint32_t cs_jump_off(uint32_t wr, uint32_t ring_b) { return ((wr & ~31u) + ring_b - ring_b / 4u) % ring_b & ~31u; }
#define CS_MIN_QUADS 256u   /* wait until this many quads (8 KiB = 1024 samples) are ready, their fm_sin_stream.h:286 (32*256 B); tail of a window may be smaller */
/* GUARD: CS_LAP_GIVEUP = lap jumps inside ONE cs_window call before it gives up (CS_LAPPED, an empty reply, NOT dead, no backoff); a firmware task must never loop forever, 2026-12-09 */
#define CS_LAP_GIVEUP 12u

/* Follow one window of win_b bytes (multiple of 32), starting at the writer. Returns CS_OK when exactly win_b bytes were demodulated in time order.
 * On a lap the reader jumps forward, the window restarts there (a window must be gap-free) and st->laps counts it. */
static inline int cs_window(const struct cs_ops *o, uint32_t ring_b, uint32_t win_b, struct cs_stats *st)
{
    if (win_b == 0u || (win_b & 31u) || (ring_b & 31u)) return CS_BADARG;
    int waited = 0;
    uint32_t idle = 0u, same = 0u, last = 0xfffffffeu, done = 0u, rd = 0u, jumps = 0u, first_wr = 0xfffffffdu;
    int fresh = 1;
    for (;;) {
        uint32_t wr = o->wr_off(o->ctx);
        if (wr == 0xffffffffu || (wr & 3u)) { o->delay(o->ctx); if (++idle > CS_STALL_MAX) return CS_NOPROGRESS; continue; }
        if (wr != last) { if (same >= CS_PAUSE_POLLS && !fresh) { st->pauses++; if (++jumps > CS_LAP_GIVEUP) return CS_LAPPED; fresh = 1; waited = 0; } /* step7: writer paused and resumed: samples around the pause are not contiguous, restart the window at the writer */ same = 0u; last = wr; } else if (waited && ++same >= CS_DEAD_POLLS) return CS_DEAD;   /* pointer did not move although time passed: ring stopped */
        if (fresh) { first_wr = wr; st->wr_first = wr; st->us_first = o->now_us ? o->now_us(o->ctx) : 0u; st->us_last = st->us_first; /* F1: a window that reads no block has duration 0, not a stale us_last */ rd = cs_start_off(wr, ring_b); done = 0u; o->reset(o->ctx); fresh = 0; st->restarts++; }
        uint32_t avail = cs_avail(wr & ~31u, rd, ring_b);
        if (cs_lapped(avail, ring_b)) {   /* producer lapped us: jump forward, restart the window there, keep going */
            st->laps++; if (++jumps > CS_LAP_GIVEUP) return CS_LAPPED;
            rd = cs_jump_off(wr, ring_b); done = 0u; first_wr = wr; o->reset(o->ctx); st->restarts++; continue;
        }
        uint32_t t_poll = o->now_us ? o->now_us(o->ctx) : 0u;      /* time of the pointer reading this block is based on */
        uint32_t rd_blk = rd, gap0 = avail;   /* judge the block being read (oldest UNREAD byte); bytes already demodulated cannot be overwritten */
        uint32_t quads = avail / 32u;
        if (quads > CS_BLOCK_QUADS) quads = CS_BLOCK_QUADS;
        uint32_t to_end = (ring_b - rd) / 32u; if (quads > to_end) quads = to_end;
        uint32_t owed = (win_b - done) / 32u; if (quads > owed) quads = owed;
        uint32_t need = owed < CS_MIN_QUADS ? owed : CS_MIN_QUADS; if (to_end < need) need = to_end;
        if (quads < need || quads == 0u) { st->polls_idle++; o->delay(o->ctx); waited = 1; if (++idle > CS_IDLE_MAX) return CS_NOPROGRESS; continue; }
        idle = 0u;
        o->block(o->ctx, rd, quads);
        st->blocks++;
        waited = quads >= CS_DEAD_MIN_QUADS;
        rd += quads * 32u; if (rd >= ring_b) rd = 0u;
        done += quads * 32u;
        /* after EVERY block the writer pointer is re-read and the block just read is lap-checked (an interrupt stall inside a block can
         * let the writer overwrite it); a hit jumps forward and restarts the window. */
        uint32_t wr2 = o->wr_off(o->ctx);
        st->wr_last = wr2; st->us_last = o->now_us ? o->now_us(o->ctx) : 0u;
        int torn = 0;
        if (o->now_us && (uint64_t)gap0 + (uint64_t)(uint32_t)(o->now_us(o->ctx) - t_poll) * CS_WR_B_PER_US > (uint64_t)ring_b) torn = 1;
        else if (wr2 != 0xffffffffu && cs_lapped(cs_avail(wr2 & ~31u, rd_blk, ring_b), ring_b)) torn = 1;
        if (torn) {
            st->laps++; if (++jumps > CS_LAP_GIVEUP) return CS_LAPPED;
            rd = (wr2 != 0xffffffffu) ? cs_jump_off(wr2, ring_b) : cs_jump_off(wr, ring_b); done = 0u; first_wr = (wr2 != 0xffffffffu) ? wr2 : wr; o->reset(o->ctx); st->restarts++; continue;
        }
        if (done >= win_b) {
            /* writer-stop check (found by cs_hosttest): a pointer identical to the one at window start means the ring stopped. */
            if (wr2 != 0xffffffffu && wr2 == first_wr && waited) return CS_DEAD;
            return CS_OK;
        }
    }
}

/* Arm policy (their rules 238fa05/fee0426): arm once, reuse when the engine still holds exactly our configuration, never re-arm
 * often; after a dead ring re-arm only after a backoff that doubles (5 s .. 160 s). Times in 1 ms ticks. */
#define CS_BACKOFF0_TICKS  250u      /* try3: first backoff 250 ms (was 5000); doubles per later arm up to CS_BACKOFF_MAX (their notes: every 0.53 s asserts, so watch for that) */
#define CS_BACKOFF_MAX     160000u
#define CS_HEALTHY_TICKS 2000u       /* step7: a ring that lived >= 2 s before it died was healthy: the next backoff restarts at CS_BACKOFF0_TICKS instead of doubling (try6: the doubling never reset and 1072 of 1468 fields ran in backoff) */
struct cs_arm { uint32_t armed_ctl; uint32_t dead; uint32_t last_arm_tick; uint32_t backoff; uint32_t arms, reuses, dead_n; uint32_t dead_tick; };
enum { CS_ARM_REUSE = 0, CS_ARM_NOW = 1, CS_ARM_WAIT = 2 };
static inline int cs_arm_decide(struct cs_arm *a, uint32_t now, uint32_t ctl_want, int cfg_identical)
{
    if (a->armed_ctl == ctl_want && cfg_identical && !a->dead) { a->reuses++; return CS_ARM_REUSE; }
    if (a->arms && (a->dead || !cfg_identical)) {                 /* a later (re-)arm: respect the backoff */
        if (a->backoff == 0u) a->backoff = CS_BACKOFF0_TICKS;
        if ((uint32_t)(now - a->last_arm_tick) < a->backoff) return CS_ARM_WAIT;
    }
    return CS_ARM_NOW;
}
static inline void cs_arm_done(struct cs_arm *a, uint32_t now, uint32_t ctl_want)
{
    if (a->arms) {
        if (a->dead_tick && (uint32_t)(a->dead_tick - a->last_arm_tick) >= CS_HEALTHY_TICKS) a->backoff = CS_BACKOFF0_TICKS;   /* step7: healthy life, no escalation */
        else a->backoff = a->backoff ? a->backoff * 2u : CS_BACKOFF0_TICKS;
        if (a->backoff > CS_BACKOFF_MAX) a->backoff = CS_BACKOFF_MAX;
    }
    a->arms++; a->armed_ctl = ctl_want; a->dead = 0u; a->last_arm_tick = now; a->dead_tick = 0u;
}
static inline void cs_mark_dead(struct cs_arm *a) { a->dead = 1u; a->dead_n++; }
static inline void cs_mark_dead_at(struct cs_arm *a, uint32_t now) { cs_mark_dead(a); a->dead_tick = now ? now : 1u; }   /* step7: remembers when, for the healthy-life rule */
#endif
