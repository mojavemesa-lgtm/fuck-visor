# vsign.py: NTSC V-axis sign in the segment (TBC) render path: -1.0f gave mirrored hues on the live NTSC bars (measured angle = -expected); the non-TBC path (line ~748) uses +1.0f.
p="fm_cvbs_demod.c"; s=open(p).read()
a="const float v_sign_f = is_pal ? (-(float)pal_vs) : -1.0f;"
assert s.count(a)==1
s=s.replace(a,"const float v_sign_f = is_pal ? (-(float)pal_vs) : 1.0f;   /* NTSC: +1 like the non-TBC path (was -1: mirrored hues on NTSC bars) */")
open(p,"w").write(s)
