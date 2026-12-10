# dbgfix.py: debug prints for the per-line burst reference build (apply AFTER colourfix.py, inside the source dir).
# Puts into the [perf] log line:  DBG uamp1e4 coh1e3 (new, per-line ref) oldcoh1e3 (old one-vector-per-segment) refcos1e3 (mean cos of burst vs its line ref) nbv
#                                 PHN 40 values = angle(burst * conj(line ref)) * 1000 over the segment (new)   PHO 40 values = same vs the old derotated segment vector
p="fm_cvbs_demod.c"; s=open(p).read()
def rep(a,b):
    global s
    assert s.count(a)==1, a
    s=s.replace(a,b,1)
rep('#include "fm_cvbs_demod.h"','#include "fm_cvbs_demod.h"\nvolatile unsigned g_dbg[8]; volatile int g_phn[40]; volatile int g_pho[40];\n')
a="            float seg_coh = u_amp_seg / (mean_amp + 1e-5f);\n"
code="""            { g_dbg[0] = (unsigned)(u_amp_seg*10000.0f); g_dbg[1] = (unsigned)(seg_coh*1000.0f); g_dbg[2] = (unsigned)n_bvalid; g_dbg[3] = (unsigned)(d->click_rate*1000.0f); g_dbg[4]++;
              g_dbg[5] = (unsigned)((uf_mag / (float)n_bvalid) / (mean_amp + 1e-5f) * 1000.0f);
              float cs = 0.0f; int cn = 0;
              float ang0 = fast_atan2f(uf_i, uf_r);
              for (int m = 0; m < n_lines; m++) if (b_ok[m] && ref_ok[m]) { float ba = fast_sqrtf(b_re[m]*b_re[m]+b_im[m]*b_im[m]) + 1e-9f; cs += (b_re[m]*ref_r[m] + b_im[m]*ref_i[m]) / ba; cn++; }
              g_dbg[6] = cn ? (unsigned)((cs / (float)cn + 1.0f) * 1000.0f) : 0u;   /* +1.0 offset so it stays unsigned */
              for (int q = 0; q < 40; q++) { int m = q * (n_lines / 40); int v = -9999, v2 = -9999;
                if (m < n_lines && b_ok[m] && ref_ok[m]) {
                  v = (int)(fast_atan2f(b_im[m]*ref_r[m] - b_re[m]*ref_i[m], b_re[m]*ref_r[m] + b_im[m]*ref_i[m]) * 1000.0f);
                  double th = wrap_2pi_d(-(double)m * (double)dphi_line); float cd = (float)fs_cos_d(th), sd = (float)fs_sin_d(th);
                  float dr = b_re[m]*cd - b_im[m]*sd, di = b_im[m]*cd + b_re[m]*sd;
                  v2 = (int)(fast_atan2f(di*uf_r/(uf_mag+1e-9f) - dr*uf_i/(uf_mag+1e-9f), dr*uf_r/(uf_mag+1e-9f) + di*uf_i/(uf_mag+1e-9f)) * 1000.0f); (void)ang0; }
                g_phn[q] = v; g_pho[q] = v2; } }
"""
rep(a,a+code)
p2=p; open(p,"w").write(s)
p="s2_sdr_daemon.c"; s=open(p).read()
c="            pp = buf_str(pp, \" ok=\"); pp = buf_u64(pp, (u64)tbc_ok);\n            *pp++ = '\\n';\n            sys_write(1, pb, (size_t)(pp - pb));\n        }\n    }\n}\n\nstatic void pipe_drain"
d=("            pp = buf_str(pp, \" ok=\"); pp = buf_u64(pp, (u64)tbc_ok);\n"
   "            { extern volatile unsigned g_dbg[8]; extern volatile int g_phn[40]; extern volatile int g_pho[40];\n"
   "              pp = buf_str(pp, \" DBG uamp1e4=\"); pp = buf_u64(pp, g_dbg[0]); pp = buf_str(pp, \" coh1e3=\"); pp = buf_u64(pp, g_dbg[1]);\n"
   "              pp = buf_str(pp, \" oldcoh1e3=\"); pp = buf_u64(pp, g_dbg[5]); pp = buf_str(pp, \" refcos1e3+1000=\"); pp = buf_u64(pp, g_dbg[6]);\n"
   "              pp = buf_str(pp, \" nbv=\"); pp = buf_u64(pp, g_dbg[2]); pp = buf_str(pp, \" cr1e3=\"); pp = buf_u64(pp, g_dbg[3]); pp = buf_str(pp, \" nseg=\"); pp = buf_u64(pp, g_dbg[4]);\n"
   "              pp = buf_str(pp, \" PHN\"); for (int q = 0; q < 40; q++) { pp = buf_str(pp, \" \"); pp = buf_s64(pp, (s64)g_phn[q]); }\n"
   "              pp = buf_str(pp, \" PHO\"); for (int q = 0; q < 40; q++) { pp = buf_str(pp, \" \"); pp = buf_s64(pp, (s64)g_pho[q]); } }\n"
   "            *pp++ = '\\n';\n            sys_write(1, pb, (size_t)(pp - pb));\n        }\n    }\n}\n\nstatic void pipe_drain")
rep(c,d)
rep("char pb[240], *pp = pb;\n            pp = buf_str(pp, \"[perf] mode=TBC","char pb[1800], *pp = pb;\n            pp = buf_str(pp, \"[perf] mode=TBC")
open(p,"w").write(s)
