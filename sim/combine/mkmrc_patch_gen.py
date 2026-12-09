# SPDX-License-Identifier: GPL-3.0-only
# Generates the MRC variant of the radio-side hook (uses s2_mrc.h). Derived from Twotoz/triversity (https://github.com/Twotoz/triversity, fpga/model/mrc_model.py), GPL-3.0-only: MRC envelope-moment weights and leaky phase tracker. This file is therefore GPL-3.0-only. Parked experiment (too slow on the radio-side processor); see notes/combine-1208.md.
import sys
src, dst = sys.argv[1], sys.argv[2]
s = open(src).read()
a = s.index("static void run_fm_demod_cmd(void *dev"); b = s.index("/* ======================= m7fast additions")
m = s[a:b].replace("static void run_fm_demod_cmd(void *dev", "static void __attribute__((noinline)) run_fm_demod_mrc_cmd(void *dev", 1)
def rep(old, new):
    global m
    assert m.count(old) == 1, (old, m.count(old)); m = m.replace(old, new)
rep("    uint32_t slot = pk.slot, dstride = pk.hold ? 2u : 1u;\n    if (rms[slot] < 80u) { a_cnt = 0u; b_cnt = 0u; }",
"""    uint32_t slot = pk.slot, dstride = pk.hold ? 2u : 1u;
    /* mrc: exactly two chains in the mask -> combine slot 0 + slot 1 in place into slot 0, demod slot 0 (DC already removed) */
    uint32_t rchk = rms[slot], mrc_done = 0u, mrc_cyc = 0u, mrc_tcyc = 0u;
    {
        uint32_t nb = (ant_mask & 1u) + ((ant_mask >> 1) & 1u) + ((ant_mask >> 2) & 1u) + ((ant_mask >> 3) & 1u);
        if (nb == 2u) {
            rchk = rms[0] > rms[1] ? rms[0] : rms[1];
            if (rchk >= 80u && npairs >= 1024u) {
                uint32_t t0 = XTASK_GET_TICK(), c0 = m7_cyc();
                uint32_t start = (wrap > 0u && wrap < npairs) ? wrap : 0u;   /* time order: the oldest pair is at `wrap` */
                int fbk = mrc_run((volatile uint32_t *)(uintptr_t)IQ_DUMP_DST, npairs, start, npairs,
                                  dc[0], dc[1], dc[2], dc[3], g_mrc_ntrain ? g_mrc_ntrain : 4096u, &mrc_tcyc);
                mrc_cyc = m7_cyc() - c0;
                mrc_stat_add(mrc_cyc, mrc_tcyc, npairs, fbk, XTASK_GET_TICK() - t0);
                slot = 0u; dc[0] = 0; dc[1] = 0; mrc_done = 1u;
            }
        } else {
            g_mrc_st[8]++;
        }
    }
    if (rchk < 80u) { a_cnt = 0u; b_cnt = 0u; }""")
rep("rms[0] | (pk.clk[0] << 16), rms[1] | (pk.clk[1] << 16),",
    "rms[0] | ((mrc_done ? (mrc_cyc >> 12) & 0xffffu : pk.clk[0]) << 16), rms[1] | ((mrc_done ? (mrc_tcyc >> 8) & 0xffffu : pk.clk[1]) << 16),")
rep("(pk.mode_used << 4) |", "(pk.mode_used << 4) | (mrc_done << 5) |")
ctl = '''/* ======================= mrc additions (2026-12-09, m7pick-settlegap-mrc) =======================
 * Runtime switch g_mrc_on (default 0 = OFF). While 0, CMD_FM_DEMOD runs run_fm_demod_cmd exactly as in settlegap.
 * CMD_MRC_CTL (20): a0 = 0 off, 1 on, 2 status only, 3 reset counters; a1 = training pairs (0 = keep, clamp 64..MRC_TRAIN_MAX).
 * Reply: 16 words g_mrc_st[] (layout below). Combine = s2_mrc.h (host-tested vs sim/combine/cmb.py).
 * With the switch ON and exactly 2 chains in the mask, reply info word0 bits 16-31 = combine cycles >> 12, info word1 bits 16-31 =
 * training cycles >> 8, info word2 bit 5 = combine applied. */
#define CMD_MRC_CTL 21u
#define MRC_MAGIC   0x3143524du      /* 'MRC1' */
#define MRC_BSS __attribute__((section(".bss.zz_mrc")))   /* new .bss section placed after the older variables; NOTE: 4 older variables did move (g_freeze_tick, g_rb_ctl, g_rx_buf, g_dwt_state/g_bench_sink), nothing reads them by address */
static volatile uint32_t g_mrc_on MRC_BSS;           /* 0 = off (default; .bss is zeroed at entry) */
static uint32_t g_mrc_ntrain MRC_BSS;               /* 0 = default 4096 (kept out of .data: the link script has no .data) */
static uint32_t g_mrc_st[16] MRC_BSS;
#define MRC_CYC() m7_cyc()
#include "s2_mrc.h"
/* g_mrc_st: 0 on, 1 windows combined, 2 last total cyc, 3 max total cyc, 4 last train cyc, 5 last pairs, 6 sum total cyc (wraps),
 * 7 fallbacks (identity EQ), 8 windows skipped (mask not 2 chains), 9 ntrain, 10 dwt_ok, 11 magic, 12 last combine-pass cyc
 * (total - train), 13 min total cyc, 14 last combine ms (ticks), 15 sum ms (ticks, wraps) */
static void mrc_stat_add(uint32_t cyc, uint32_t tcyc, uint32_t pairs, int fb, uint32_t ticks)
{
    g_mrc_st[1]++; g_mrc_st[2] = cyc; if (cyc > g_mrc_st[3]) g_mrc_st[3] = cyc;
    g_mrc_st[4] = tcyc; g_mrc_st[5] = pairs; g_mrc_st[6] += cyc; g_mrc_st[7] += (uint32_t)(fb != 0);
    g_mrc_st[12] = cyc - tcyc;
    if (g_mrc_st[13] == 0u || cyc < g_mrc_st[13]) g_mrc_st[13] = cyc;
    g_mrc_st[14] = ticks; g_mrc_st[15] += ticks;
}
'''
tail = '''
static void __attribute__((noinline)) run_mrc_ctl_cmd(void *dev, uint32_t op, uint32_t ntrain)
{
    int ok = m7_dwt_init();
    if (op == 0u) g_mrc_on = 0u;
    if (op == 1u) g_mrc_on = 1u;
    if (op == 3u) { for (int i = 0; i < 16; i++) g_mrc_st[i] = 0u; }
    if (ntrain != 0u) g_mrc_ntrain = ntrain < 64u ? 64u : (ntrain > MRC_TRAIN_MAX ? MRC_TRAIN_MAX : ntrain);
    g_mrc_st[0] = g_mrc_on; g_mrc_st[9] = g_mrc_ntrain ? g_mrc_ntrain : 4096u; g_mrc_st[10] = (uint32_t)ok; g_mrc_st[11] = MRC_MAGIC;
    send_rsp(dev, CMD_MRC_CTL, 0u, g_mrc_st, sizeof(g_mrc_st));
}

static void __attribute__((noinline)) mrc_default(void *dev, const struct odji_req *req)
{
    if (req->cmd == CMD_MRC_CTL) run_mrc_ctl_cmd(dev, req->a0, req->a1);
    else send_rsp(dev, req->cmd, 0xdead0001u, NULL, 0u);   /* exactly the old default branch */
}

'''
t = s.index("static void odji_sdr_task(void *arg)")
s = s[:t] + ctl + "\n" + m.rstrip() + "\n" + tail + s[t:]
old = "        case CMD_FM_DEMOD: {\n            run_fm_demod_cmd(opened, req->a0, req->a1, req->a2, req->a3);\n            break;\n        }\n"
assert s.count(old) == 1
s = s.replace(old, """        case CMD_FM_DEMOD: {
            if (__builtin_expect(g_mrc_on != 0u, 0)) run_fm_demod_mrc_cmd(opened, req->a0, req->a1, req->a2, req->a3);
            else run_fm_demod_cmd(opened, req->a0, req->a1, req->a2, req->a3);
            break;
        }
""")
o2 = "        default:\n            send_rsp(opened, req->cmd, 0xdead0001u, NULL, 0u);\n"
assert s.count(o2) == 1
s = s.replace(o2, "        default:\n            mrc_default(opened, req);\n")
open(dst, "w").write(s)
