import sys
p="fm_cvbs_demod.c"; s=open(p).read()
s=s.replace('#include "fm_cvbs_demod.h"','#include "fm_cvbs_demod.h"\nvolatile unsigned g_dbg[8];\n',1)
a="            float uf_mag = fast_sqrtf(uf_r * uf_r + uf_i * uf_i);\n            u_amp_seg = uf_mag / (float)n_bvalid;\n            float mean_amp = amp_sum / (float)n_bvalid;\n            float seg_coh = u_amp_seg / (mean_amp + 1e-5f);\n"
assert a in s
s=s.replace(a,a+"            g_dbg[0] = (unsigned)(u_amp_seg*10000.0f); g_dbg[1] = (unsigned)(seg_coh*1000.0f); g_dbg[2] = (unsigned)n_bvalid; g_dbg[3] = (unsigned)(d->click_rate*1000.0f); g_dbg[4]++;\n",1)
b="        if (n_bvalid >= 12) {\n            float uf_r, uf_i;"
assert b in s
s=s.replace(b,"        g_dbg[5] = (unsigned)n_bvalid; g_dbg[6]++;\n"+b,1)
open(p,"w").write(s)
p="s2_sdr_daemon.c"; s=open(p).read()
c="            pp = buf_str(pp, \" ok=\"); pp = buf_u64(pp, (u64)tbc_ok);\n            *pp++ = '\\n';\n            sys_write(1, pb, (size_t)(pp - pb));\n        }\n    }\n}\n\nstatic void pipe_drain"
assert c in s
d="            pp = buf_str(pp, \" ok=\"); pp = buf_u64(pp, (u64)tbc_ok);\n            { extern volatile unsigned g_dbg[8]; pp = buf_str(pp, \" DBG uamp1e4=\"); pp = buf_u64(pp, g_dbg[0]); pp = buf_str(pp, \" coh1e3=\"); pp = buf_u64(pp, g_dbg[1]); pp = buf_str(pp, \" nbv=\"); pp = buf_u64(pp, g_dbg[2]); pp = buf_str(pp, \" cr1e3=\"); pp = buf_u64(pp, g_dbg[3]); pp = buf_str(pp, \" nseg=\"); pp = buf_u64(pp, g_dbg[4]); pp = buf_str(pp, \" nbv0=\"); pp = buf_u64(pp, g_dbg[5]); pp = buf_str(pp, \" nbcalls=\"); pp = buf_u64(pp, g_dbg[6]); }\n            *pp++ = '\\n';\n            sys_write(1, pb, (size_t)(pp - pb));\n        }\n    }\n}\n\nstatic void pipe_drain"
s=s.replace(c,d,1)
s=s.replace("char pb[240], *pp = pb;\n            pp = buf_str(pp, \"[perf] mode=TBC","char pb[400], *pp = pb;\n            pp = buf_str(pp, \"[perf] mode=TBC",1)
open(p,"w").write(s)
