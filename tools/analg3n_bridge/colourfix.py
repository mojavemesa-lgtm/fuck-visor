# colourfix.py: per-line burst reference for AnalG3N fm_cvbs_demod.c (run inside the source dir). Adds a +-W line local mean of the burst vectors
# as the colour reference of every line, and uses it for the colour-killer test too (replaces the one-vector-per-segment reference).
p="fm_cvbs_demod.c"; s=open(p).read()
def rep(a,b):
    global s
    assert s.count(a)==1, a
    s=s.replace(a,b,1)
# 1) render ctx fields
rep("    const uint8_t   *line_locked, *b_ok;\n    uint8_t         *row_written;",
    "    const uint8_t   *line_locked, *b_ok;\n    const float     *ref_r, *ref_i;   /* per-line burst reference (unit vector) */\n    const uint8_t   *ref_ok;\n    uint8_t         *row_written;")
# 2) render: use per-line reference
rep("""            double th_m = wrap_2pi_d((double)m * (double)c->dphi_line);
            float cm = (float)fs_cos_d(th_m);
            float sm = (float)fs_sin_d(th_m);
            float ur = c->uf_unit_r * cm - c->uf_unit_i * sm;
            float ui = c->uf_unit_r * sm + c->uf_unit_i * cm;
""","""            float ur, ui;
            if (c->ref_ok[m]) {
                /* per-line reference: local mean of burst vectors (+-CVBS_BREF_W lines), follows the phase ramp and the 3-line saw-tooth */
                ur = c->ref_r[m]; ui = c->ref_i[m];
            } else {
                double th_m = wrap_2pi_d((double)m * (double)c->dphi_line);
                float cm = (float)fs_cos_d(th_m);
                float sm = (float)fs_sin_d(th_m);
                ur = c->uf_unit_r * cm - c->uf_unit_i * sm;
                ui = c->uf_unit_r * sm + c->uf_unit_i * cm;
            }
""")
# 3) arrays + window define
rep("    uint8_t b_ok[TBC_MAX_LINES];\n    float sh_sorted[TBC_MAX_LINES];",
    "    uint8_t b_ok[TBC_MAX_LINES];\n    float ref_r[TBC_MAX_LINES];\n    float ref_i[TBC_MAX_LINES];\n    uint8_t ref_ok[TBC_MAX_LINES];\n    for (int m = 0; m < n_lines; m++) ref_ok[m] = 0u;\n    float sh_sorted[TBC_MAX_LINES];")
rep("#define TBC_MAX_LINES 384\n","#define TBC_MAX_LINES 384\n#ifndef CVBS_BREF_W\n#define CVBS_BREF_W 12   /* burst reference = mean of burst vectors over m-W .. m+W (25 lines = 8 periods of the 3-line pattern) */\n#endif\n")
# 4) per-line reference + killer stats
rep("""            u_amp_seg = uf_mag / (float)n_bvalid;
""","""            /* Per-line burst reference (box mean of +-CVBS_BREF_W lines, prefix sums, no libm). The old one-vector-per-segment sum lost lock because the
             * burst phase ramps along a segment (about -0.02 rad/line) and has a 3-line saw-tooth; here every line gets the local mean instead. */
            {
                float pr[TBC_MAX_LINES + 1], pq[TBC_MAX_LINES + 1];
                int   pn[TBC_MAX_LINES + 1];
                pr[0] = 0.0f; pq[0] = 0.0f; pn[0] = 0;
                for (int m = 0; m < n_lines; m++) {
                    float vr = 0.0f, vi = 0.0f; int vn = 0;
                    if (b_ok[m]) {
                        vr = b_re[m]; vi = b_im[m]; vn = 1;
                        if (is_pal) {   /* undo the PAL V-switch like the render does, so all lines add in one phase */
                            const float inv_s2p = 0.70710678f;
                            int pv = ((m & 1) == 0) ? pal_even_vsign : -pal_even_vsign;
                            float tr, ti;
                            if (pv > 0) { tr = inv_s2p * (vr + vi); ti = inv_s2p * (vi - vr); }
                            else        { tr = inv_s2p * (vr - vi); ti = inv_s2p * (vi + vr); }
                            vr = tr; vi = ti;
                        }
                    }
                    pr[m + 1] = pr[m] + vr; pq[m + 1] = pq[m] + vi; pn[m + 1] = pn[m] + vn;
                }
                float ua_sum = 0.0f; int ua_n = 0;
                for (int m = 0; m < n_lines; m++) {
                    int lo = m - CVBS_BREF_W; if (lo < 0) lo = 0;
                    int hi = m + CVBS_BREF_W; if (hi > n_lines - 1) hi = n_lines - 1;
                    int cnt = pn[hi + 1] - pn[lo];
                    if (cnt < 4) continue;
                    float ar = pr[hi + 1] - pr[lo], ai = pq[hi + 1] - pq[lo];
                    float mg = fast_sqrtf(ar * ar + ai * ai);
                    if (mg < 1e-6f) continue;
                    float inv_mg = 1.0f / mg;
                    ref_r[m] = ar * inv_mg; ref_i[m] = ai * inv_mg; ref_ok[m] = 1u;
                    if (b_ok[m]) { ua_sum += mg / (float)cnt; ua_n++; }
                }
                int last = -1;           /* lines without enough neighbours take the nearest reference (forward, then backward) */
                for (int m = 0; m < n_lines; m++) {
                    if (ref_ok[m]) last = m;
                    else if (last >= 0) { ref_r[m] = ref_r[last]; ref_i[m] = ref_i[last]; ref_ok[m] = 2u; }
                }
                last = -1;
                for (int m = n_lines - 1; m >= 0; m--) {
                    if (ref_ok[m]) last = m;
                    else if (last >= 0) { ref_r[m] = ref_r[last]; ref_i[m] = ref_i[last]; ref_ok[m] = 2u; }
                }
                u_amp_seg = (ua_n > 0) ? (ua_sum / (float)ua_n) : 0.0f;
            }
""")
# 5) hand to render ctx
rep("rctx.row_written = row_written;","rctx.row_written = row_written;\n    rctx.ref_r = ref_r; rctx.ref_i = ref_i; rctx.ref_ok = ref_ok;")
open(p,"w").write(s)
