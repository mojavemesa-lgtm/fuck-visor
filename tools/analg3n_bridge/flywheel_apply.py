import sys
p='s2_sdr_daemon.c'
s=open(p).read()
def rep(old,new,cnt=1):
    global s
    assert s.count(old)==cnt,(s.count(old),old[:60])
    s=s.replace(old,new)

# 0. config + state
rep("static int bb_wait_for_wr(u64 target, u32 expected_epoch)",
"""/* ---- FIELD FLYWHEEL (own design, 2026-12-10): place each full-field decode window so the vertical sync sits FLY_LEAD lines after
 * the window start, so every commit holds one whole field. The next field start is predicted from the last detection + field length. ---- */
#ifndef FLY_ON
#define FLY_ON       1        /* 1 = flywheel scheduling, 0 = old random-phase windows */
#endif
#ifndef FLY_LEAD
#define FLY_LEAD     20.0     /* lines between window start and field start (detector needs >= ~17 lines of lead) */
#endif
#define FLY_TOL      6.0      /* detection counts as agreeing with the prediction within this many lines */
#define FLY_MAXMISS  6u       /* GUARD: misses in a row before the flywheel drops lock and re-acquires; normal loss-of-lock logic, shown as fmiss in the perf line, 2026-12-10 */
#define FLY_GAIN     0.25     /* share of the measured phase error applied to the next prediction */
#define FLY_ABS(x)   ((x) < 0.0 ? -(x) : (x))
static int bb_wait_for_wr(u64 target, u32 expected_epoch)""")

rep("    u64    last_full_end     = 0ULL;\n",
"""    u64    last_full_end     = 0ULL;
    int    fly_valid = 0, fly_prev_ok = 0;          /* flywheel locked / previous window was a good detection */
    double fly_v = 0.0, fly_flen = 0.0, fly_prev_meas = 0.0; /* predicted next field start (abs sample), field length (samples), last measured start */
    u32    fly_bad = 0u, fly_miss = 0u, fly_cnt_miss = 0u, fly_cnt_bad = 0u, fly_cnt_drop = 0u, fly_cnt_lock = 0u;
""")

rep("""            seen_epoch   = cur_epoch;
            last_vmode   = cur_vmode;
            slice_locked = 0;""","""            seen_epoch   = cur_epoch;
            last_vmode   = cur_vmode;
            fly_valid    = 0;
            slice_locked = 0;""")
rep("""            __atomic_store_n(&g_bb_paused, 1u, __ATOMIC_RELEASE);
            slice_locked = 0;""","""            __atomic_store_n(&g_bb_paused, 1u, __ATOMIC_RELEASE);
            fly_valid = 0;
            slice_locked = 0;""")

rep("""        if (next_min > need_wr) need_wr = next_min;

        if (!bb_wait_for_wr(need_wr, seen_epoch)) {
            continue;
        }
        u64 wr_now = __atomic_load_n(&g_bb_wr, __ATOMIC_ACQUIRE);
        if (wr_now < (u64)field_b) continue;
        /* Always snap to the LATEST live field_b bytes -> ZERO queueing backlog! */
        u64 win_start = wr_now - (u64)field_b;
        last_full_end = wr_now;
""","""        if (next_min > need_wr) need_wr = next_min;

        int fly_use = 0; u64 fly_ws = 0ULL;
        if (FLY_ON && fly_valid && g_demod.tbc_L_exact > 200.0) {
            double wsd = fly_v - FLY_LEAD * g_demod.tbc_L_exact;
            double wr_pk = (double)__atomic_load_n(&g_bb_wr, __ATOMIC_ACQUIRE);
            if (wsd + (double)field_b + 2.0 * fly_flen < wr_pk) {   /* more than 2 fields behind: drop whole fields, no backlog */
                double nf = (double)(u64)((wr_pk - (wsd + (double)field_b)) / fly_flen) - 1.0;
                fly_v += nf * fly_flen; wsd += nf * fly_flen; fly_cnt_drop += (u32)nf;
            }
            if (wsd >= (double)ep_start) {
                fly_use = 1; fly_ws = (u64)(wsd + 0.5);
                need_wr = fly_ws + (u64)field_b;
            } else {
                fly_valid = 0;
            }
        }

        if (!bb_wait_for_wr(need_wr, seen_epoch)) {
            continue;
        }
        u64 wr_now = __atomic_load_n(&g_bb_wr, __ATOMIC_ACQUIRE);
        if (wr_now < (u64)field_b) continue;
        /* Free-run: snap to the LATEST live field_b bytes -> ZERO queueing backlog! Flywheel: the window that starts FLY_LEAD lines before the predicted field start. */
        u64 win_start = fly_use ? fly_ws : (wr_now - (u64)field_b);
        if (fly_use && wr_now > win_start + (u64)(BB_RING_SZ - 65536u)) { fly_valid = 0; continue; }
        last_full_end = fly_use ? (fly_ws + (u64)field_b) : wr_now;
""")

rep("""        int reset_deint_after_full = 0;
        if (cvbs_ok) {
            g_nolock_streak = 0u;""","""        int fly_gate = 1;   /* 0 = do not commit this window to the picture */
        if (FLY_ON) {
            const double Ld = g_demod.tbc_L_exact;
            int det = (cvbs_ok && g_demod.tbc_has_vsync && Ld > 200.0) ? 1 : 0;
            double v_meas = (double)win_start + g_demod.tbc_vsync_off;   /* measured field start, absolute sample */
            if (fly_use) {
                if (det) {
                    double err = v_meas - fly_v;                          /* + = field started later than predicted (samples) */
                    if (FLY_ABS(err) <= FLY_TOL * Ld) {
                        if (fly_prev_ok) {                                /* field length from two consecutive detections, slow average */
                            double dl = v_meas - fly_prev_meas;
                            if (FLY_ABS(dl - fly_flen) < Ld) fly_flen += (dl - fly_flen) * (1.0 / 16.0);
                        }
                        fly_prev_meas = v_meas; fly_prev_ok = 1;
                        fly_v += fly_flen + FLY_GAIN * err;
                        fly_bad = 0u; fly_miss = 0u;
                    } else {                                              /* detection and prediction disagree */
                        fly_gate = 0; fly_cnt_bad++; fly_prev_ok = 0;
                        if (++fly_bad >= 3u) { fly_v = v_meas + fly_flen; fly_bad = 0u; }  /* third time in a row: believe the detection */
                        else fly_v += fly_flen;
                    }
                } else {
                    fly_gate = 0; fly_cnt_miss++; fly_prev_ok = 0; fly_v += fly_flen;
                    if (++fly_miss >= FLY_MAXMISS) { fly_valid = 0; fly_miss = 0u; }
                }
            } else if (det) {                                             /* acquire from a free-run window */
                fly_flen = 262.5 * Ld; fly_v = v_meas + fly_flen; fly_prev_meas = v_meas; fly_prev_ok = 1;
                fly_valid = 1; fly_bad = 0u; fly_miss = 0u; fly_cnt_lock++;
            }
        }

        int reset_deint_after_full = 0;
        if (cvbs_ok) {
            g_nolock_streak = 0u;""")

rep("            if (g_demod.tbc_has_vsync && g_demod.tbc_L_exact > 200.0 && g_demod.tbc_last_seg_lo >= 0.0) {",
    "            if (!FLY_ON && g_demod.tbc_has_vsync && g_demod.tbc_L_exact > 200.0 && g_demod.tbc_last_seg_lo >= 0.0) {")
rep("        if (!hold_good) {\n            u32 fnum    = ++g_pipe_frames;\n            u32 seq_now = ++g_shm_seq_counter;\n            u64 t_r0    = now_us();\n            render_live_video_band(",
    "        if (!hold_good && fly_gate) {\n            u32 fnum    = ++g_pipe_frames;\n            u32 seq_now = ++g_shm_seq_counter;\n            u64 t_r0    = now_us();\n            render_live_video_band(")
rep('            pp = buf_str(pp, " ok="); pp = buf_u64(pp, (u64)tbc_ok);\n',
    '            pp = buf_str(pp, " ok="); pp = buf_u64(pp, (u64)tbc_ok);\n            pp = buf_str(pp, " fly="); pp = buf_u64(pp, (u64)fly_valid); pp = buf_str(pp, " flock="); pp = buf_u64(pp, (u64)fly_cnt_lock);\n            pp = buf_str(pp, " fmiss="); pp = buf_u64(pp, (u64)fly_cnt_miss); pp = buf_str(pp, " fbad="); pp = buf_u64(pp, (u64)fly_cnt_bad); pp = buf_str(pp, " fdrop="); pp = buf_u64(pp, (u64)fly_cnt_drop);\n')
open(p,'w').write(s)
