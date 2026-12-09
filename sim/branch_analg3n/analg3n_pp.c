/* analg3n_pp.c - scalar (non-NEON) host copy of the AnalG3N decoder post-filter.
 * SPDX-License-Identifier: MIT   (copied from yi5/AnalG3N sdr/fm_cvbs_demod.c, commit d624f1d, lines 2765-3147;
 * (c) 2026 LAP87 / AnalG3N authors; the source repo LICENSE is MIT, so the MIT notice is kept.)
 * Changes: CVBS_HAS_NEON forced 0 (their own scalar #else branch), TNR off (single frames), 640x360 ARGB in/out. */
#include <stdint.h>
#include <string.h>
#define CVBS_HAS_NEON 0
#define CVBS_OUT_W 640
#define CVBS_OUT_H_MAX 360
#define PP_PAD 16
static uint8_t  s_pp_y[CVBS_OUT_H_MAX][CVBS_OUT_W + 2 * PP_PAD];
static uint8_t  s_pp_u[CVBS_OUT_H_MAX][CVBS_OUT_W + 2 * PP_PAD];
static uint8_t  s_pp_v[CVBS_OUT_H_MAX][CVBS_OUT_W + 2 * PP_PAD];
static uint8_t  s_prev_y[CVBS_OUT_H_MAX][CVBS_OUT_W];
static uint8_t  s_prev_u[CVBS_OUT_H_MAX][CVBS_OUT_W];
static uint8_t  s_prev_v[CVBS_OUT_H_MAX][CVBS_OUT_W];
int ag_chaos_thr = 52; /* our knob; AnalG3N value 52 */
static uint16_t s_pp_chaos[CVBS_OUT_H_MAX];
typedef struct { uint32_t *fb; int active_h, y_base, pp_y_lo, pp_y_hi, use_tnr, save_tnr; } tbc_pp_ctx_t;
static inline int median3i(int a, int b, int c)
{
    if (a > b) { int t = a; a = b; b = t; }
    if (b > c) { int t = b; b = c; c = t; }
    if (a > b) { b = a; }
    return b;
}
static void tbc_pp_chaos_slice(int rel_y0, int rel_y1, int slice_id, void *vctx)
{
    (void)slice_id;
    tbc_pp_ctx_t *c = (tbc_pp_ctx_t *)vctx;
    const int y0 = c->y_base + rel_y0;
    const int y1 = c->y_base + rel_y1;
    const int min_y = c->pp_y_lo;
    const int max_y = c->pp_y_hi - 1;
    for (int y = y0; y < y1; y++) {
        uint8_t *py = &s_pp_y[y][PP_PAD];
        uint8_t *pu = &s_pp_u[y][PP_PAD];
        uint8_t *pv = &s_pp_v[y][PP_PAD];
        py[-1] = py[0]; py[CVBS_OUT_W] = py[CVBS_OUT_W - 1];
        pu[-1] = pu[0]; pu[CVBS_OUT_W] = pu[CVBS_OUT_W - 1];
        pv[-1] = pv[0]; pv[CVBS_OUT_W] = pv[CVBS_OUT_W - 1];

        int ym = (y - 2 >= min_y) ? (y - 2) : min_y;
        int yp = (y + 2 <= max_y) ? (y + 2) : max_y;
        const uint8_t *puu = &s_pp_u[ym][PP_PAD], *pud = &s_pp_u[yp][PP_PAD];
        const uint8_t *pvu = &s_pp_v[ym][PP_PAD], *pvd = &s_pp_v[yp][PP_PAD];

        uint16_t chaos = 0u;
        int x = 6;
#if CVBS_HAS_NEON && defined(__aarch64__)
        const uint8x16_t v_26 = vdupq_n_u8(26);
        const uint8x16_t v_18 = vdupq_n_u8(18);
        uint16x8_t v_acc = vdupq_n_u16(0);
        for (; x + 32 <= CVBS_OUT_W - 2; x += 32) {
            uint8x16_t uc  = vld2q_u8(pu  + x).val[0];
            uint8x16_t vc  = vld2q_u8(pv  + x).val[0];
            uint8x16_t ul  = vld2q_u8(pu  + x - 6).val[0];
            uint8x16_t vl  = vld2q_u8(pv  + x - 6).val[0];
            uint8x16_t dh  = vqaddq_u8(vabdq_u8(uc, ul), vabdq_u8(vc, vl));
            uint8x16_t mh  = vcgtq_u8(dh, v_26);
            uint8x16_t uu  = vld2q_u8(puu + x).val[0];
            uint8x16_t vu  = vld2q_u8(pvu + x).val[0];
            uint8x16_t ud  = vld2q_u8(pud + x).val[0];
            uint8x16_t vd  = vld2q_u8(pvd + x).val[0];
            uint8x16_t du  = vqaddq_u8(vabdq_u8(uc, uu), vabdq_u8(vc, vu));
            uint8x16_t dd  = vqaddq_u8(vabdq_u8(uc, ud), vabdq_u8(vc, vd));
            uint8x16_t mv  = vorrq_u8(vcgtq_u8(du, v_18), vcgtq_u8(dd, v_18));
            uint8x16_t hit = vshrq_n_u8(vandq_u8(mh, mv), 7);
            v_acc = vpadalq_u8(v_acc, hit);
        }
        chaos = vaddvq_u16(v_acc);
#endif
        for (; x < CVBS_OUT_W - 2; x += 2) {
            int uc = (int)pu[x], vc = (int)pv[x];
            int dh_u = uc - (int)pu[x - 6]; if (dh_u < 0) dh_u = -dh_u;
            int dh_v = vc - (int)pv[x - 6]; if (dh_v < 0) dh_v = -dh_v;
            if (dh_u + dh_v > 26) {
                int du_u = uc - (int)puu[x]; if (du_u < 0) du_u = -du_u;
                int dv_u = vc - (int)pvu[x]; if (dv_u < 0) dv_u = -dv_u;
                int du_d = uc - (int)pud[x]; if (du_d < 0) du_d = -du_d;
                int dv_d = vc - (int)pvd[x]; if (dv_d < 0) dv_d = -dv_d;
                if ((du_u + dv_u > 18) || (du_d + dv_d > 18)) chaos++;
            }
        }
        s_pp_chaos[y] = chaos;
    }
}

/* Pass 2: Branchless AArch64 NEON planar Y/U/V filter + chroma-only confetti eraser + YUV->ARGB32 pack */
static void tbc_pp_yuv_slice(int rel_y0, int rel_y1, int slice_id, void *vctx)
{
    (void)slice_id;
    tbc_pp_ctx_t *c = (tbc_pp_ctx_t *)vctx;
    const int y0 = c->y_base + rel_y0;
    const int y1 = c->y_base + rel_y1;
    const int min_y = c->pp_y_lo;
    const int max_y = c->pp_y_hi - 1;
    for (int y = y0; y < y1; y++) {
        int ym = (y > min_y) ? (y - 1) : min_y;
        int yp = (y < max_y) ? (y + 1) : max_y;
        const uint8_t *__restrict__ yc0 = &s_pp_y[y][PP_PAD];
        const uint8_t *__restrict__ yu0 = &s_pp_y[ym][PP_PAD];
        const uint8_t *__restrict__ yd0 = &s_pp_y[yp][PP_PAD];
        const uint8_t *__restrict__ uc0 = &s_pp_u[y][PP_PAD];
        const uint8_t *__restrict__ uu0 = &s_pp_u[ym][PP_PAD];
        const uint8_t *__restrict__ ud0 = &s_pp_u[yp][PP_PAD];
        const uint8_t *__restrict__ vc0 = &s_pp_v[y][PP_PAD];
        const uint8_t *__restrict__ vu0 = &s_pp_v[ym][PP_PAD];
        const uint8_t *__restrict__ vd0 = &s_pp_v[yp][PP_PAD];
        uint32_t *__restrict__ dst = &c->fb[y * CVBS_OUT_W];

        /* Multi-row wild RGB-confetti band: replace CHROMA ONLY (U & V) from nearest clean rows,
         * keeping this row's own crisp Luma Y intact -> ZERO vertical smearing on detailed scenes! */
        const int row_chaos = (s_pp_chaos[y] >= (unsigned)ag_chaos_thr) ? 1 : 0;
        int clean_up = -1, clean_dn = -1;
        if (row_chaos) {
            for (int dy = 1; dy <= 12 && y - dy >= min_y; dy++) {
                if (s_pp_chaos[y - dy] < 44u) { clean_up = y - dy; break; }
            }
            for (int dy = 1; dy <= 12 && y + dy <= max_y; dy++) {
                if (s_pp_chaos[y + dy] < 44u) { clean_dn = y + dy; break; }
            }
        }
        const uint8_t *__restrict__ u_cup = (clean_up >= 0) ? &s_pp_u[clean_up][PP_PAD] : (const uint8_t *)0;
        const uint8_t *__restrict__ v_cup = (clean_up >= 0) ? &s_pp_v[clean_up][PP_PAD] : (const uint8_t *)0;
        const uint8_t *__restrict__ u_cdn = (clean_dn >= 0) ? &s_pp_u[clean_dn][PP_PAD] : u_cup;
        const uint8_t *__restrict__ v_cdn = (clean_dn >= 0) ? &s_pp_v[clean_dn][PP_PAD] : v_cup;
        if (!u_cup && u_cdn) { u_cup = u_cdn; v_cup = v_cdn; }

        const int use_tnr  = c->use_tnr;
        const int save_tnr = c->save_tnr;
        uint8_t *__restrict__ py_prev = &s_prev_y[y][0];
        uint8_t *__restrict__ pu_prev = &s_prev_u[y][0];
        uint8_t *__restrict__ pv_prev = &s_prev_v[y][0];

#if CVBS_HAS_NEON
        /* Tighten luma impulse median on RF-blip chaos rows (14 vs 26) to calm faint 2 ms luma dashes */
        const uint8x16_t v_sp_thr  = vdupq_n_u8(row_chaos ? 14 : 26);
        const uint8x16_t v_y_thr   = vdupq_n_u8(20);
        const uint8x16_t v_cs_thr  = vdupq_n_u8(20);
        const uint8x16_t v_c_thr   = vdupq_n_u8(26);
        const uint8x16_t v_tnr_y   = vdupq_n_u8(9);
        const uint8x16_t v_tnr_yc  = vdupq_n_u8(11);
        const uint8x16_t v_tnr_c   = vdupq_n_u8(12);
        const uint8x16_t v_blk     = vdupq_n_u8(3);
        const uint8x16_t v_128u    = vdupq_n_u8(128);
        const uint8x16_t v_alpha   = vdupq_n_u8(255);
        const int16x8_t  v_128s    = vdupq_n_s16(128);

        for (int x = 0; x < CVBS_OUT_W; x += 16) {
            /* 1. Luma Y: selective 2D impulse median [yu, yl, yd, yul] + edge-gated 5-tap denoise + edge unsharp */
            uint8x16_t yc  = vld1q_u8(yc0 + x);
            uint8x16_t yl  = vld1q_u8(yc0 + x - 1);
            uint8x16_t yr  = vld1q_u8(yc0 + x + 1);
            uint8x16_t yu  = vld1q_u8(yu0 + x);
            uint8x16_t yd  = vld1q_u8(yd0 + x);
            uint8x16_t yul = vld1q_u8(yu0 + x - 1);

            uint8x16_t ymin = vminq_u8(vminq_u8(yu, yl), vminq_u8(yd, yul));
            uint8x16_t ymax = vmaxq_u8(vmaxq_u8(yu, yl), vmaxq_u8(yd, yul));
            uint8x16_t is_sp = vorrq_u8(vcltq_u8(yc, vqsubq_u8(ymin, v_sp_thr)),
                                        vcgtq_u8(yc, vqaddq_u8(ymax, v_sp_thr)));
            yc = vbslq_u8(is_sp, neon_median3_u8(yu, yl, yd), yc);

            uint8x16_t ml = vcltq_u8(vabdq_u8(yl, yc), v_y_thr);
            uint8x16_t mr = vcltq_u8(vabdq_u8(yr, yc), v_y_thr);
            uint8x16_t mu = vcltq_u8(vabdq_u8(yu, yc), v_y_thr);
            uint8x16_t md = vcltq_u8(vabdq_u8(yd, yc), v_y_thr);
            uint8x16_t fl = vbslq_u8(ml, yl, yc);
            uint8x16_t fr = vbslq_u8(mr, yr, yc);
            uint8x16_t fu = vbslq_u8(mu, yu, yc);
            uint8x16_t fd = vbslq_u8(md, yd, yc);
            uint8x16_t yf = vrhaddq_u8(yc, vrhaddq_u8(vrhaddq_u8(fl, fr), vrhaddq_u8(fu, fd)));

            uint8x16_t ys = yf;
            if (!row_chaos) {
                uint8x16_t edge_m  = vmvnq_u8(vandq_u8(vandq_u8(ml, mr), vandq_u8(mu, md)));
                uint8x16_t raw_avg = vrhaddq_u8(vrhaddq_u8(yl, yr), vrhaddq_u8(yu, yd));
                uint8x16_t pos_sh  = vandq_u8(vshrq_n_u8(vqsubq_u8(yf, raw_avg), 2), edge_m);
                uint8x16_t neg_sh  = vandq_u8(vshrq_n_u8(vqsubq_u8(raw_avg, yf), 2), edge_m);
                ys = vqsubq_u8(vqaddq_u8(yf, pos_sh), neg_sh);
            }
            uint8x16_t y_sub = vqsubq_u8(ys, v_blk);
            uint8x16_t y_out = vqaddq_u8(y_sub, vshrq_n_u8(y_sub, 5));

            /* 2. Chroma U & V: confetti-band chroma median OR 1-row spike median + edge-gated 5-tap smooth */
            uint8x16_t u_out, v_out;
            if (row_chaos) {
                if (u_cup) {
                    u_out = neon_median3_u8(vld1q_u8(u_cup + x), vld1q_u8(u_cdn + x), vld1q_u8(u_cup + x - 1));
                    v_out = neon_median3_u8(vld1q_u8(v_cup + x), vld1q_u8(v_cdn + x), vld1q_u8(v_cup + x - 1));
                } else {
                    u_out = v_128u;
                    v_out = v_128u;
                }
            } else {
                uint8x16_t uc = vld1q_u8(uc0 + x);
                uint8x16_t ul = vld1q_u8(uc0 + x - 1);
                uint8x16_t ur = vld1q_u8(uc0 + x + 1);
                uint8x16_t uu = vld1q_u8(uu0 + x);
                uint8x16_t ud = vld1q_u8(ud0 + x);

                uint8x16_t vc = vld1q_u8(vc0 + x);
                uint8x16_t vl = vld1q_u8(vc0 + x - 1);
                uint8x16_t vr = vld1q_u8(vc0 + x + 1);
                uint8x16_t vu = vld1q_u8(vu0 + x);
                uint8x16_t vd = vld1q_u8(vd0 + x);

                uint8x16_t usp = vandq_u8(vcgtq_u8(vabdq_u8(uc, uu), v_cs_thr),
                                          vcgtq_u8(vabdq_u8(uc, ud), v_cs_thr));
                uint8x16_t vsp = vandq_u8(vcgtq_u8(vabdq_u8(vc, vu), v_cs_thr),
                                          vcgtq_u8(vabdq_u8(vc, vd), v_cs_thr));
                uint8x16_t csp = vorrq_u8(usp, vsp);
                uc = vbslq_u8(csp, neon_median3_u8(uu, ul, ud), uc);
                vc = vbslq_u8(csp, neon_median3_u8(vu, vl, vd), vc);

                uint8x16_t ufl = vbslq_u8(vcltq_u8(vabdq_u8(ul, uc), v_c_thr), ul, uc);
                uint8x16_t ufr = vbslq_u8(vcltq_u8(vabdq_u8(ur, uc), v_c_thr), ur, uc);
                uint8x16_t ufu = vbslq_u8(vcltq_u8(vabdq_u8(uu, uc), v_c_thr), uu, uc);
                uint8x16_t ufd = vbslq_u8(vcltq_u8(vabdq_u8(ud, uc), v_c_thr), ud, uc);
                u_out = vrhaddq_u8(uc, vrhaddq_u8(vrhaddq_u8(ufl, ufr), vrhaddq_u8(ufu, ufd)));

                uint8x16_t vfl = vbslq_u8(vcltq_u8(vabdq_u8(vl, vc), v_c_thr), vl, vc);
                uint8x16_t vfr = vbslq_u8(vcltq_u8(vabdq_u8(vr, vc), v_c_thr), vr, vc);
                uint8x16_t vfu = vbslq_u8(vcltq_u8(vabdq_u8(vu, vc), v_c_thr), vu, vc);
                uint8x16_t vfd = vbslq_u8(vcltq_u8(vabdq_u8(vd, vc), v_c_thr), vd, vc);
                v_out = vrhaddq_u8(vc, vrhaddq_u8(vrhaddq_u8(vfl, vfr), vrhaddq_u8(vfu, vfd)));
            }

            /* 2b. Zero-ghosting static-only temporal NR:
             *     - Y: 75% cur / 25% prev ONLY where |cur - prev| < 9 (moving pixels = 100% live!)
             *     - U/V: 50% cur / 50% prev ONLY where luma & chroma are BOTH static (zero color trails!) */
            if (use_tnr) {
                uint8x16_t yp_v = vld1q_u8(py_prev + x);
                uint8x16_t dy_t = vabdq_u8(y_out, yp_v);
                y_out = vbslq_u8(vcltq_u8(dy_t, v_tnr_y), vrhaddq_u8(y_out, vrhaddq_u8(y_out, yp_v)), y_out);
                if (!row_chaos) {
                    uint8x16_t up_v = vld1q_u8(pu_prev + x);
                    uint8x16_t vp_v = vld1q_u8(pv_prev + x);
                    uint8x16_t st_y = vcltq_u8(dy_t, v_tnr_yc);
                    uint8x16_t st_u = vandq_u8(st_y, vcltq_u8(vabdq_u8(u_out, up_v), v_tnr_c));
                    uint8x16_t st_v = vandq_u8(st_y, vcltq_u8(vabdq_u8(v_out, vp_v), v_tnr_c));
                    u_out = vbslq_u8(st_u, vrhaddq_u8(u_out, up_v), u_out);
                    v_out = vbslq_u8(st_v, vrhaddq_u8(v_out, vp_v), v_out);
                }
            }
            if (save_tnr) {
                vst1q_u8(py_prev + x, y_out);
                vst1q_u8(pu_prev + x, u_out);
                vst1q_u8(pv_prev + x, v_out);
            }

            /* 3. Exact overflow-free Q7 YUV -> ARGB32 pack (16 pixels = 64 B via single vst4q_u8!) */
            int16x8_t y_lo = vreinterpretq_s16_u16(vmovl_u8(vget_low_u8(y_out)));
            int16x8_t u_lo = vsubq_s16(vreinterpretq_s16_u16(vmovl_u8(vget_low_u8(u_out))), v_128s);
            int16x8_t v_lo = vsubq_s16(vreinterpretq_s16_u16(vmovl_u8(vget_low_u8(v_out))), v_128s);
            uint8x8_t r_lo = vqmovun_s16(vaddq_s16(y_lo, vrshrq_n_s16(vmulq_n_s16(v_lo, 181), 7)));
            uint8x8_t g_lo = vqmovun_s16(vsubq_s16(y_lo, vrshrq_n_s16(vaddq_s16(vmulq_n_s16(u_lo, 44), vmulq_n_s16(v_lo, 92)), 7)));
            uint8x8_t b_lo = vqmovun_s16(vaddq_s16(y_lo, vrshrq_n_s16(vmulq_n_s16(u_lo, 228), 7)));

            int16x8_t y_hi = vreinterpretq_s16_u16(vmovl_u8(vget_high_u8(y_out)));
            int16x8_t u_hi = vsubq_s16(vreinterpretq_s16_u16(vmovl_u8(vget_high_u8(u_out))), v_128s);
            int16x8_t v_hi = vsubq_s16(vreinterpretq_s16_u16(vmovl_u8(vget_high_u8(v_out))), v_128s);
            uint8x8_t r_hi = vqmovun_s16(vaddq_s16(y_hi, vrshrq_n_s16(vmulq_n_s16(v_hi, 181), 7)));
            uint8x8_t g_hi = vqmovun_s16(vsubq_s16(y_hi, vrshrq_n_s16(vaddq_s16(vmulq_n_s16(u_hi, 44), vmulq_n_s16(v_hi, 92)), 7)));
            uint8x8_t b_hi = vqmovun_s16(vaddq_s16(y_hi, vrshrq_n_s16(vmulq_n_s16(u_hi, 228), 7)));

            uint8x16x4_t bgra;
            bgra.val[0] = vcombine_u8(b_lo, b_hi);
            bgra.val[1] = vcombine_u8(g_lo, g_hi);
            bgra.val[2] = vcombine_u8(r_lo, r_hi);
            bgra.val[3] = v_alpha;
            vst4q_u8((uint8_t *)&dst[x], bgra);
        }
#else
        const int sp_thr_s = row_chaos ? 14 : 26;
        for (int x = 0; x < CVBS_OUT_W; x++) {
            int yc = yc0[x], yl = yc0[x - 1], yr = yc0[x + 1], yu = yu0[x], yd = yd0[x], yul = yu0[x - 1];
            int ymin = yu < yl ? yu : yl, ymax = yu > yl ? yu : yl;
            if (yd < ymin) ymin = yd; else if (yd > ymax) ymax = yd;
            if (yul < ymin) ymin = yul; else if (yul > ymax) ymax = yul;
            if (yc < ymin - sp_thr_s || yc > ymax + sp_thr_s) yc = median3i(yu, yl, yd);

            int dyl = yl - yc; if (dyl < 0) dyl = -dyl;
            int dyr = yr - yc; if (dyr < 0) dyr = -dyr;
            int dyu = yu - yc; if (dyu < 0) dyu = -dyu;
            int dyd = yd - yc; if (dyd < 0) dyd = -dyd;
            int yf = ((yc << 2) + (dyl < 20 ? yl : yc) + (dyr < 20 ? yr : yc)
                                + (dyu < 20 ? yu : yc) + (dyd < 20 ? yd : yc) + 4) >> 3;
            int ysh = (!row_chaos && (dyl >= 20 || dyr >= 20 || dyu >= 20 || dyd >= 20))
                          ? ((yf - ((yl + yr + yu + yd) >> 2)) >> 2) : 0;
            int yo = yf + ysh - 3; if (yo < 0) yo = 0;
            yo += (yo >> 5); if (yo > 255) yo = 255;

            int uo, vo;
            if (row_chaos) {
                if (u_cup) {
                    uo = median3i(u_cup[x], u_cdn[x], u_cup[x - 1]);
                    vo = median3i(v_cup[x], v_cdn[x], v_cup[x - 1]);
                } else { uo = 128; vo = 128; }
            } else {
                int uc = uc0[x], ul = uc0[x - 1], ur = uc0[x + 1], uu = uu0[x], ud = ud0[x];
                int vc = vc0[x], vl = vc0[x - 1], vr = vc0[x + 1], vu = vu0[x], vd = vd0[x];
                int duu = uc - uu; if (duu < 0) duu = -duu;
                int dud = uc - ud; if (dud < 0) dud = -dud;
                int dvu = vc - vu; if (dvu < 0) dvu = -dvu;
                int dvd = vc - vd; if (dvd < 0) dvd = -dvd;
                if ((duu > 20 && dud > 20) || (dvu > 20 && dvd > 20)) {
                    uc = median3i(uu, ul, ud);
                    vc = median3i(vu, vl, vd);
                }
                int dul = ul - uc; if (dul < 0) dul = -dul;
                int dur = ur - uc; if (dur < 0) dur = -dur;
                duu = uu - uc; if (duu < 0) duu = -duu;
                dud = ud - uc; if (dud < 0) dud = -dud;
                uo = ((uc << 2) + (dul < 26 ? ul : uc) + (dur < 26 ? ur : uc)
                                + (duu < 26 ? uu : uc) + (dud < 26 ? ud : uc) + 4) >> 3;
                int dvl = vl - vc; if (dvl < 0) dvl = -dvl;
                int dvr = vr - vc; if (dvr < 0) dvr = -dvr;
                dvu = vu - vc; if (dvu < 0) dvu = -dvu;
                dvd = vd - vc; if (dvd < 0) dvd = -dvd;
                vo = ((vc << 2) + (dvl < 26 ? vl : vc) + (dvr < 26 ? vr : vc)
                                + (dvu < 26 ? vu : vc) + (dvd < 26 ? vd : vc) + 4) >> 3;
            }
            if (use_tnr) {
                int dy_t = yo - (int)py_prev[x]; if (dy_t < 0) dy_t = -dy_t;
                if (dy_t < 9) yo = (yo * 3 + (int)py_prev[x] + 2) >> 2;
                if (!row_chaos && dy_t < 11) {
                    int du_t = uo - (int)pu_prev[x]; if (du_t < 0) du_t = -du_t;
                    int dv_t = vo - (int)pv_prev[x]; if (dv_t < 0) dv_t = -dv_t;
                    if (du_t < 12) uo = (uo + (int)pu_prev[x] + 1) >> 1;
                    if (dv_t < 12) vo = (vo + (int)pv_prev[x] + 1) >> 1;
                }
            }
            if (save_tnr) {
                py_prev[x] = (uint8_t)yo;
                pu_prev[x] = (uint8_t)uo;
                pv_prev[x] = (uint8_t)vo;
            }
            int du = uo - 128, dv = vo - 128;
            int ro = yo + ((181 * dv + 64) >> 7);
            int go = yo - ((44 * du + 92 * dv + 64) >> 7);
            int bo = yo + ((228 * du + 64) >> 7);
            if (ro < 0) ro = 0; else if (ro > 255) ro = 255;
            if (go < 0) go = 0; else if (go > 255) go = 255;
            if (bo < 0) bo = 0; else if (bo > 255) bo = 255;
            dst[x] = 0xff000000u | ((uint32_t)ro << 16) | ((uint32_t)go << 8) | (uint32_t)bo;
        }
#endif
    }
}

/* ---- our driver: 640x360 ARGB in place (unpack as in their tbc_unpack_row_argb_to_yuv, A:2780-2800) ---- */
void analg3n_pp_frame(uint32_t *px)
{
    for (int y = 0; y < 360; y++) {
        uint8_t *py = &s_pp_y[y][PP_PAD], *pu = &s_pp_u[y][PP_PAD], *pv = &s_pp_v[y][PP_PAD];
        for (int x = 0; x < 640; x++) {
            uint32_t p = px[y * 640 + x];
            int r = (p >> 16) & 255, g = (p >> 8) & 255, b = p & 255;
            int yv = (77 * r + 150 * g + 29 * b + 128) >> 8;
            int u8 = 128 + (((b - yv) * 144 + 128) >> 8), v8 = 128 + (((r - yv) * 181 + 128) >> 8);
            if (yv < 0) yv = 0; else if (yv > 255) yv = 255;
            if (u8 < 0) u8 = 0; else if (u8 > 255) u8 = 255;
            if (v8 < 0) v8 = 0; else if (v8 > 255) v8 = 255;
            py[x] = yv; pu[x] = u8; pv[x] = v8;
        }
    }
    tbc_pp_ctx_t c = { px, 360, 0, 0, 360, 0, 0 };
    tbc_pp_chaos_slice(0, 360, 0, &c);
    tbc_pp_yuv_slice(0, 360, 0, &c);
}
int analg3n_pp_chaos_rows(void) { int n = 0; for (int y = 0; y < 360; y++) n += s_pp_chaos[y] >= 52; return n; }
