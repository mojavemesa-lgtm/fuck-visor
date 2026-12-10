import struct,sys,collections
d=open(sys.argv[1],'rb').read(); SZ=int(sys.argv[2]) if len(sys.argv)>2 else 32; n=len(d)//SZ
R=[struct.unpack('<8I',d[i*SZ:i*SZ+32]) for i in range(n)]
ts=[r[1] for r in R]; dur=(ts[-1]-ts[0])/1e6
print("records",n,"span_s %.1f"%dur, "commits/s %.1f"%(n/dur))
seqs=[r[0] for r in R]; gaps=sum(1 for a,b in zip(seqs,seqs[1:]) if b!=a+1); print("seq gaps (missed commits)",gaps, "seq span",seqs[-1]-seqs[0]+1)
fl=collections.Counter(r[2] for r in R); print("flags",fl.most_common(6))
band=collections.Counter((r[3]&0xffff,r[3]>>16) for r in R); print("dirty bands",band.most_common(5))
hs=[(r[4],r[5]) for r in R]; uniq=len(set(hs)); print("unique full-picture hashes",uniq,"= %.1f/s"%(uniq/dur))
rep=sum(1 for a,b in zip(hs,hs[1:]) if a==b); print("identical to previous commit",rep,"%.1f/s"%(rep/dur))
rows=[r[6] for r in R[1:]]; mad=[r[7]/16 for r in R[1:]]
import statistics as S
print("rows changed vs prev: mean %.0f median %d; frac with all 316 rows changed %.2f"%(S.mean(rows),S.median(rows),sum(1 for x in rows if x>=300)/len(rows)))
print("MAD green vs prev: median %.2f mean %.2f p10 %.2f p90 %.2f"%(S.median(mad),S.mean(mad),sorted(mad)[len(mad)//10],sorted(mad)[9*len(mad)//10]))
# histogram
h=collections.Counter(min(int(m),30) for m in mad); print(sorted(h.items()))
ok=sum(1 for r in R if r[2]&8); print("flag bit3 (cvbs ok) commits %d = %.1f/s ; not ok %.1f/s"%(ok,ok/dur,(n-ok)/dur))
# per-second ts intervals
iv=[(b-a)/1000 for a,b in zip(ts,ts[1:])]; print("interval ms median %.1f p10 %.1f p90 %.1f"%(S.median(iv),sorted(iv)[len(iv)//10],sorted(iv)[9*len(iv)//10]))
