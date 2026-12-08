# fix24 -> fix25 patch (ant4 + AUTO4). Run once on a fresh copy of s2_sdr_daemon_fix24.c:
#   cp sim/s2_sdr_daemon_fix24.c sim/s2_sdr_daemon_fix25.c && python3 patch_daemon.py sim/s2_sdr_daemon_fix25.c
import sys
p = sys.argv[1]; s = open(p).read()
def r(a, b, n=1):
    global s
    c = s.count(a)
    assert c == n, (a[:90], c)
    s = s.replace(a, b)

# --- old declaration moves up (daemon_amask needs it before wt_commit)
r("static u32 g_amask_ovr;   /* fix24: set-amask override */\n", "")

# --- wintime row: new fields
r("    u32 filled, wk, nA, hsync, rms_x10, cvbs, cls, dem_us;\n};",
  "    u32 filled, wk, nA, hsync, rms_x10, cvbs, cls, dem_us;\n"
  "    u32 amask, a4act, slotw, rms0, rms1;   /* fix25: mask asked, AUTO4 active candidate, hook slot word (read-back), both chains' rms */\n};")

# --- AUTO4 block before wt_commit
A4 = r'''/* ======================= fix25: AUTO4 = automatic choice among up to 4 chain masks (cur_ant == 0) =================
 * Own code (2026-12-08, design notes/ant4-auto-1208.md). Candidates are rx chain masks; default pairs 0x0c (ANT2+ANT3)
 * and 0x03 (ANT0+ANT1). With a pair the hook already takes the stronger of its 2 chains per window (slot), so in-pair
 * switching costs nothing. Between candidates: every A4_PROBE_EVERY-th request uses another candidate (round robin);
 * windows are scored in capture order (worker phase 2): picture 1000, data without picture 300, empty 0. Dead-phase
 * windows (gain byte3 == 0xec, ~85 % empty on any antenna) are not scored. Drop: A4_DROP_N scored non-picture windows
 * in a row on the active candidate -> switch to the best other at once. Probe: another candidate's EWMA > active +
 * A4_HYST after >= A4_MINPROBE probes -> switch. Starts on cand[0] = 0x0c (ANT2 = bench pick). */
#define A4_PROBE_EVERY 16u
#define A4_DROP_N 3u
#define A4_HYST 150
#define A4_MINPROBE 4u
#define A4_EMPTY_N 24u   /* phase unknown (no gain read): this many empty windows in a row count as a drop */
#define A4_OLDPROBE 0    /* old 2-antenna CMD_SCAN_CH diversity probe (~25 % fps): off in fix25, AUTO = AUTO4 */
struct a4_state {
    u32 nc, cand[4], act, k;
    s32 ew[4]; u32 seen[4], nprobe[4];
    u32 miss, empty;
    u32 nsw, from, to, why;   /* last switch; why 1 drop, 2 probe, 3 empty run */
    u64 t_sw;
    u32 scored, dead, foreign;
};
static struct a4_state g_a4 = { 2u, { 0x0cu, 0x03u, 0u, 0u }, 0u, 0u, {0}, {0}, {0}, 0u, 0u, 0u, 0u, 0u, 0u, 0ULL, 0u, 0u, 0u };
static volatile u32 g_a4_on = 1u;   /* main thread: cur_ant == 0 and no set-amask override */
static const char *const A4_WHY[4] = { "?", "drop", "probe", "empty-run" };
static void a4_reset(void)
{
    struct a4_state *a = &g_a4;
    for (u32 i = 0; i < 4u; i++) { a->ew[i] = 0; a->seen[i] = 0u; a->nprobe[i] = 0u; }
    a->act = 0u; a->miss = 0u; a->empty = 0u;
}
static u32 a4_mask(u32 k)   /* mask for request number k */
{
    const struct a4_state *a = &g_a4;
    u32 act = a->act < a->nc ? a->act : 0u;
    if (a->nc <= 1u || (k % A4_PROBE_EVERY) != A4_PROBE_EVERY - 1u) return a->cand[act];
    u32 idx = (act + 1u + (k / A4_PROBE_EVERY) % (a->nc - 1u)) % a->nc;
    return a->cand[idx];
}
static void a4_switch(u32 to, u32 why)
{
    struct a4_state *a = &g_a4;
    a->from = a->cand[a->act]; a->to = a->cand[to]; a->why = why;
    a->act = to; a->miss = 0u; a->empty = 0u;
    for (u32 i = 0; i < 4u; i++) a->nprobe[i] = 0u;
    a->t_sw = now_us();
    __atomic_fetch_add(&a->nsw, 1u, __ATOMIC_RELEASE);
}
static u32 a4_best_other(void)
{
    const struct a4_state *a = &g_a4;
    u32 best = (a->act + 1u) % a->nc; s32 bs = -1;
    for (u32 i = 0; i < a->nc; i++) {
        if (i == a->act) continue;
        s32 v = a->seen[i] ? a->ew[i] : 500;   /* never measured: middle score */
        if (v > bs) { bs = v; best = i; }
    }
    return best;
}
/* one window, in capture order. m = mask the hook used (slot word bits 24-31), cls as wintime (0 empty, 1 weak, 2 picture) */
static void a4_feed(u32 m, u32 cls, int gain_ok, u32 gain_b3)
{
    struct a4_state *a = &g_a4;
    if (a->nc < 2u || a->act >= a->nc) return;
    u32 c = 4u;
    for (u32 i = 0; i < a->nc; i++) if (a->cand[i] == m) { c = i; break; }
    if (c >= a->nc) { a->foreign++; return; }
    if (gain_ok && gain_b3 == 0xecu) { a->dead++; return; }
    a->scored++;
    s32 sc = cls == 2u ? 1000 : cls == 1u ? 300 : 0;
    a->ew[c] = a->seen[c] ? a->ew[c] + (sc - a->ew[c]) / 8 : sc; a->seen[c]++;
    if (c == a->act) {
        if (cls == 2u) { a->miss = 0u; a->empty = 0u; return; }
        if (!gain_ok && cls == 0u) {   /* phase unknown: an empty window may be the dead phase, only a long run counts */
            if (++a->empty >= A4_EMPTY_N) a4_switch(a4_best_other(), 3u);
            return;
        }
        a->empty = 0u;
        if (++a->miss >= A4_DROP_N) a4_switch(a4_best_other(), 1u);
    } else {
        a->nprobe[c]++;
        if (a->nprobe[c] >= A4_MINPROBE && a->ew[c] > a->ew[a->act] + A4_HYST) a4_switch(c, 2u);
    }
}
/* fix25 bug 1: ONE place decides the chain mask, used by the request AND the pre-sent request
 * (fix24 presend ignored set-amask -> every 2nd window was a mismatch and thrown away) */
static u32 g_amask_ovr;   /* fix24: set-amask override */
static u32 daemon_amask(u32 cur_ant, u32 k)
{
    if (g_amask_ovr) return g_amask_ovr;
    if (cur_ant == 1u) return 0x04u;
    if (cur_ant == 2u) return 0x08u;
    return a4_mask(k);
}
static u32 g_wt_amask;   /* fix25: mask of the request being committed (main thread, set before wt_commit) */

static u32 wt_commit('''
r("static u32 wt_commit(", A4)

# --- wt_commit stores mask + active candidate
r("    w->radio = (u32)radio; w->pre = (u32)pre_used; w->ok = r->ok; w->qd = qd; w->cap_us = cap_us;\n",
  "    w->radio = (u32)radio; w->pre = (u32)pre_used; w->ok = r->ok; w->qd = qd; w->cap_us = cap_us;\n"
  "    w->amask = g_wt_amask; w->a4act = g_a4_on ? g_a4.cand[g_a4.act < 4u ? g_a4.act : 0u] : 0u;   /* fix25 */\n")

# --- wt_fill: AUTO4 feed (also when wintime is off) + read-back columns
r('''    if (!g_wt_on || seq == 0u) return;
    struct wt_row *w = &g_wt[seq % WT_N];
    if (w->seq != seq) return;
    u32 nA = (radio && len >= 16u) ? ((const u32 *)buf)[3] : 0u;
    w->wk = wk;''',
'''    struct wt_row *w = (g_wt_on && seq != 0u) ? &g_wt[seq % WT_N] : 0;
    if (w && w->seq != seq) w = 0;
    u32 nA = (radio && len >= 16u) ? ((const u32 *)buf)[3] : 0u;
    if (radio && len >= 16u) {   /* fix25: slot word = slot | readback mask<<8 | readback enable<<16 | mask used<<24 */
        const u32 *inf = (const u32 *)buf;
        u32 c0 = nA == 0u ? 0u : (hs < WT_PIC_HS ? 1u : 2u);
        u32 m = inf[2] >> 24; if (m == 0u && w) m = w->amask;
        if (g_a4_on) a4_feed(m, c0, w ? (int)w->gain_ok : 0, w ? ((w->gain >> 24) & 0xffu) : 0u);
        if (w) { w->slotw = inf[2]; w->rms0 = inf[0]; w->rms1 = inf[1]; }
    }
    if (!w) return;
    w->wk = wk;''')

# --- csv header + row
r('fit_n,gain_ok,gain_word,gain_b3\\n";', 'fit_n,gain_ok,gain_word,gain_b3,amask,a4_act,slotw,rb_mask,rb_en,used_mask,slot,rms0,rms1\\n";')
r("    C(w->fit_n); C(w->gain_ok); C(w->gain); p = buf_u64(p, (w->gain >> 24) & 0xffu); *p++ = '\\n'; *p = 0;",
  "    C(w->fit_n); C(w->gain_ok); C(w->gain); C((w->gain >> 24) & 0xffu);\n"
  "    C(w->amask); C(w->a4act); C(w->slotw); C((w->slotw >> 8) & 0xffu); C((w->slotw >> 16) & 1u); C(w->slotw >> 24); C(w->slotw & 1u); C(w->rms0);\n"
  "    p = buf_u64(p, w->rms1); *p++ = '\\n'; *p = 0;   /* fix25 */")

# --- radio reply: slot word carries more than the slot now
r("    u32 slot = info[2], nA = info[3];\n    if (slot > 1u || nA > nbytes - 16u) { g_radio_bad = 1; goto out; }",
  "    u32 slot = info[2] & 1u, nA = info[3];   /* fix25: ant4 hook packs read-back + mask into bits 8-31 */\n"
  "    if ((info[2] & 0xfeu) != 0u || nA > nbytes - 16u) { g_radio_bad = 1; goto out; }")

# --- old diversity probe off (worker: 3 places, main: 3 places)
r("        if (j->ant == 0u) {\n            u32 interval", "        if (j->ant == 0u && A4_OLDPROBE) {\n            u32 interval")
r("if (j->ant == 0u && !is_rf_mute && ++div.unlock_streak", "if (j->ant == 0u && A4_OLDPROBE && !is_rf_mute && ++div.unlock_streak")
r("if (j->ant == 0u && !is_rf_mute && ++div.probe_ctr", "if (j->ant == 0u && A4_OLDPROBE && !is_rf_mute && ++div.probe_ctr")
r("                                if (cur_ant == 0u) diversity_probe(fd, nf, 1, &div);\n", "                                if (cur_ant == 0u && A4_OLDPROBE) diversity_probe(fd, nf, 1, &div);\n", 2)
r('''                            if (cur_ant == 0u) {
                                u32 nf = mhz_to_nf(cur_freq);
                                if (cur_mode == 1 && nf) diversity_probe(fd, nf, 1, &div);
                            }''',
'''                            if (cur_ant == 0u) {
                                a4_reset();   /* fix25: AUTO = AUTO4, starts on cand[0] */
                                u32 nf = mhz_to_nf(cur_freq);
                                if (A4_OLDPROBE && cur_mode == 1 && nf) diversity_probe(fd, nf, 1, &div);
                            }''')

# --- set-auto4 command (next to set-amask)
r('''                        } else if (starts_with(line, "set-antenna ")) {''',
'''                        } else if (starts_with(line, "set-auto4 ")) {
                            const char *mp = peek_skip(line + 10); u32 mv = 0, n = 0, cm[4] = { 0u, 0u, 0u, 0u }; int okk = 1;   /* fix25: AUTO4 candidates, 1..4 masks 0x01..0x0f */
                            while (n < 4u && *mp && peek_hex(&mp, &mv) == 0) { if (mv == 0u || mv > 0x0fu) { okk = 0; break; } cm[n++] = mv; mp = peek_skip(mp); }
                            if (okk && n >= 1u) { g_a4.nc = 0u; for (u32 i = 0; i < 4u; i++) g_a4.cand[i] = cm[i]; g_a4.nc = n; a4_reset();
                                char *p = peek_ts(g_peek_txt); p = buf_str(p, "auto4 candidates n="); p = buf_u64(p, n); p = buf_str(p, " first="); p = peek_h8(p, cm[0]); p = buf_str(p, "\\n"); peek_append(g_peek_txt, (size_t)(p - g_peek_txt)); }
                            else peek_append("set-auto4 REFUSED (1..4 masks 0x01..0x0f)\\n", 42);
                        } else if (starts_with(line, "set-antenna ")) {''')

# --- request mask: one function (bug 1)
r('''            u32 amask;
            if (cur_ant == 1u)      amask = 0x04u;
            else if (cur_ant == 2u) amask = 0x08u;
            else                    amask = div.active_ant ? 0x08u : 0x04u;
            if (g_amask_ovr) amask = g_amask_ovr;   /* fix24 */
            { static u32 last_am = 0xffffffffu; if (amask != last_am) {''',
'''            g_a4_on = (cur_ant != 1u && cur_ant != 2u && !g_amask_ovr) ? 1u : 0u;
            u32 amask = daemon_amask(cur_ant, g_a4.k);   /* fix25 bug 1: same function as the presend */
            g_wt_amask = amask;
            { static u32 last_nsw; u32 nsw = __atomic_load_n(&g_a4.nsw, __ATOMIC_ACQUIRE);
              if (nsw != last_nsw) { last_nsw = nsw; char *p = peek_ts(g_peek_txt); p = buf_str(p, "auto4 switch "); p = peek_h8(p, g_a4.from); p = buf_str(p, "->"); p = peek_h8(p, g_a4.to);
                p = buf_str(p, " why="); p = buf_str(p, A4_WHY[g_a4.why & 3u]); p = buf_str(p, " n="); p = buf_u64(p, nsw); p = buf_str(p, " t_sw_us="); p = buf_u64(p, g_a4.t_sw); p = buf_str(p, "\\n"); peek_append(g_peek_txt, (size_t)(p - g_peek_txt)); } }
            { u32 am_log = g_a4_on ? g_a4.cand[g_a4.act < 4u ? g_a4.act : 0u] : amask;   /* fix25: probe windows are not logged */
              static u32 last_am = 0xffffffffu; if (am_log != last_am) {''')
r('''last_am = amask; char *p = peek_ts(g_peek_txt); p = buf_str(p, "amask applied to capture request = "); p = peek_h8(p, amask);''',
  '''last_am = am_log; char *p = peek_ts(g_peek_txt); p = buf_str(p, g_a4_on ? "amask (AUTO4 active) = " : "amask applied to capture request = "); p = peek_h8(p, am_log);''')

# request counter advances once per request; the presend asks the mask of the NEXT request
r('''            u64 tc1 = now_us();
            if (g_wt_on) {   /* fix18''', '''            u64 tc1 = now_us();
            g_a4.k++;   /* fix25: next request number (presend below uses it) */
            if (g_wt_on) {   /* fix18''')
r("                u32 nam = (cur_ant == 1u) ? 0x04u : (cur_ant == 2u) ? 0x08u : (div.active_ant ? 0x08u : 0x04u);",
  "                u32 nam = daemon_amask(cur_ant, g_a4.k);   /* fix25 bug 1: was without g_amask_ovr */")

open(p, 'w').write(s)
print("patched", p)
