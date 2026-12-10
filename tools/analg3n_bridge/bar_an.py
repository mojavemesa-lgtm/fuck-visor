# bar_an.py FILE [dbgfmt] : bar-end spread of a shmstat run (40-byte records, see shmstat.c). Prints histogram of bar_end rows,
# mode, % of commits within +-3 rows of the mode, spread (p5..p95), commits/s, and bar_top spread.
import struct,sys,collections
d=open(sys.argv[1],"rb").read(); n=len(d)//40
R=[struct.unpack("<10I",d[i*40:i*40+40]) for i in range(n)]
dur=(R[-1][1]-R[0][1])/1e6
top=[r[8]&0xffff for r in R]; end=[r[8]>>16 for r in R]
ok=[e for e in end if e!=0xffff]
c=collections.Counter(ok); mode=c.most_common(1)[0][0]
st=sum(1 for e in ok if abs(e-mode)<=3)
s=sorted(ok)
print("commits %d span %.1fs rate %.1f/s; no-bar %d"%(n,dur,n/dur,n-len(ok)))
print("bar_end mode %d; within +-3 of mode: %.1f%%; min %d p5 %d median %d p95 %d max %d (p5..p95 spread %d rows)"%(mode,100.0*st/len(ok),s[0],s[len(s)//20],s[len(s)//2],s[19*len(s)//20],s[-1],s[19*len(s)//20]-s[len(s)//20]))
ct=collections.Counter(t for t in top if t!=0xffff); print("bar_top mode %d (%.1f%% within +-3); min %d max %d"%(ct.most_common(1)[0][0],100.0*sum(v for t,v in ct.items() if abs(t-ct.most_common(1)[0][0])<=3)/sum(ct.values()),min(ct),max(ct)))
h=collections.Counter(e//10*10 for e in ok); print("hist(10-row bins):",sorted(h.items()))
