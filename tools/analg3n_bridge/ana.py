import sys,re
rows=[]
for l in open(sys.argv[1]):
    p=l.split()
    if len(p)<4: continue
    t=int(p[0]); seq=int(p[1]); w9=int(p[2]); w10=int(p[3])
    fr=lk=None
    for x in p[4:]:
        if x.startswith("demod_radio_frames="): fr=int(x.split("=")[1])
        if x.startswith("demod_radio_locked="): lk=int(x.split("=")[1])
    rows.append((t,seq,w9,w10,fr,lk))
t0,s0=rows[0][0],rows[0][1]; t1,s1=rows[-1][0],rows[-1][1]
d=[rows[i+1][1]-rows[i][1] for i in range(len(rows)-1)]
dt=t1-t0
print("n=%d span=%ds pics=%d pics/s=%.2f"%(len(rows),dt,s1-s0,(s1-s0)/dt))
# skip first 20 s warm-up too
r2=[r for r in rows if r[0]>=t0+20]; dt2=r2[-1][0]-r2[0][0]
print("after 20s warmup: pics/s=%.2f"%((r2[-1][1]-r2[0][1])/dt2))
# stalls: 2-s windows with <10 pics
st=sum(1 for i in range(len(rows)-2) if rows[i+2][1]-rows[i][1]<10)
z=sum(1 for x in d if x==0)
print("stall windows(<10 pics in 2 s)=%d  seconds with 0 pics=%d  min/max per-s=%d/%d"%(st,z,min(d),max(d)))
if rows[-1][4] is not None and rows[0][4] is not None and rows[-1][4]!=rows[0][4]:
    print("ours lock%% = %.1f (locked %d / frames %d)"%(100*(rows[-1][5]-rows[0][5])/(rows[-1][4]-rows[0][4]),rows[-1][5]-rows[0][5],rows[-1][4]-rows[0][4]))
if rows[-1][2]!=rows[0][2]:
    print("bridge lock%% = %.1f (word10 %d / word9 %d)"%(100*(rows[-1][3]-rows[0][3])/(rows[-1][2]-rows[0][2]),rows[-1][3]-rows[0][3],rows[-1][2]-rows[0][2]))
