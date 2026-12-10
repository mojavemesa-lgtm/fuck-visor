p="fm_cvbs_demod.c"; s=open(p).read()
a="        if (d_pairs >= 8) {\n            dphi_line = fast_atan2f(di_sum, dr_sum) / (float)step_m;"
assert a in s
s=s.replace(a,"        { float sq=0; for (int m = step_m; m < n_lines; m++) if (b_ok[m] && b_ok[m-step_m]) sq += b_re[m]*b_re[m]+b_im[m]*b_im[m]; g_dbg[7] = (unsigned)(fast_sqrtf(dr_sum*dr_sum+di_sum*di_sum)/(sq+1e-9f)*1000.0f); g_dbg[2] = (unsigned)(int)(fast_atan2f(di_sum, dr_sum)*1000.0f + 5000.0f); }\n"+a,1)
open(p,"w").write(s)
p="s2_sdr_daemon.c"; s=open(p).read()
s=s.replace('pp = buf_str(pp, " nbv="); pp = buf_u64(pp, g_dbg[2]);','pp = buf_str(pp, " dphi1e3+5000="); pp = buf_u64(pp, g_dbg[2]); pp = buf_str(pp, " paircoh1e3="); pp = buf_u64(pp, g_dbg[7]);',1)
open(p,"w").write(s)
