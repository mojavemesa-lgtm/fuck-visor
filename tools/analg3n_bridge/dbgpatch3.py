p="fm_cvbs_demod.c"; s=open(p).read()
s=s.replace("volatile unsigned g_dbg[8];","volatile unsigned g_dbg[8]; volatile int g_ph[40]; volatile int g_ph_n;",1)
a="            float seg_coh = u_amp_seg / (mean_amp + 1e-5f);\n"
assert a in s
code="""            if (seg_coh < 0.3f && n_bvalid > 150) { g_ph_n++;
              for (int q = 0; q < 40; q++) { int m = q * (n_lines / 40); int v = -9999; if (m < n_lines && b_ok[m]) { double th = wrap_2pi_d(-(double)m * (double)dphi_line); float cd = (float)fs_cos_d(th), sd = (float)fs_sin_d(th); float dr = b_re[m]*cd - b_im[m]*sd, di = b_re[m]*sd + b_im[m]*cd; v = (int)(fast_atan2f(di, dr)*1000.0f); } g_ph[q] = v; } }
"""
s=s.replace(a,a+code,1)
open(p,"w").write(s)
p="s2_sdr_daemon.c"; s=open(p).read()
s=s.replace('pp = buf_str(pp, " nbcalls="); pp = buf_u64(pp, g_dbg[6]); }','pp = buf_str(pp, " nbcalls="); pp = buf_u64(pp, g_dbg[6]); { extern volatile int g_ph[40]; pp = buf_str(pp, " PH"); for (int q = 0; q < 40; q++) { pp = buf_str(pp, " "); pp = buf_s64(pp, (s64)g_ph[q]); } } }',1)
s=s.replace("char pb[400]","char pb[800]",1)
open(p,"w").write(s)
