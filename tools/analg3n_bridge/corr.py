import struct,sys,collections
d=open(sys.argv[1],"rb").read(); n=len(d)//40
R=[struct.unpack("<10I",d[i*40:i*40+40]) for i in range(n)]
J={}
for l in open(sys.argv[2],errors="ignore"):
    if l.startswith("JT "):
        a,b=l.split("|"); f=[int(x) for x in a.split()[1:]]; g=[int(x) for x in b.split()]
        J[f[0]]=(f[1:],g)
rows=[]
for r in R:
    if r[0] in J:
        f,g=J[r[0]]; rows.append((r[8]>>16, r[8]&0xffff, f, g, r[0]))
print("joined",len(rows),"of",n)
# f index: 0 nvs 1 prim 2 n_lines 3 has_vs 4 vlen 5 vcent*100 6 vsorig+1000 7 L*1000 8 nw 9 fw 10 lw 11 count 12 t0 13 par+1 14 locked
import statistics as S
def corr(x,y):
    mx,my=S.mean(x),S.mean(y); sx=sum((a-mx)**2 for a in x)**.5; sy=sum((b-my)**2 for b in y)**.5
    return sum((a-mx)*(b-my) for a,b in zip(x,y))/(sx*sy+1e-9)
names=["nvs","prim","n_lines","has_vs","vlen","vcent","vsorig","L","nw","fw","lw","count","t0","par","locked"]
E=[r[0] for r in rows]
for i,nm in enumerate(names):
    v=[r[2][i] for r in rows]
    print("%-8s corr with bar_end %+.2f  min %d max %d"%(nm,corr(E,v),min(v),max(v)))
c=collections.Counter(r[2][0] for r in rows); print("nvs",c)
# bar_end by vlen and by vcent bin
for key,nm,fn in ((4,"vlen",lambda x:x),(6,"vsorig/20",lambda x:x//20*20-1000),(5,"vcent/20 lines",lambda x:x//2000*20)):
    g=collections.defaultdict(list)
    for r in rows: g[fn(r[2][key])].append(r[0])
    print(nm,{k:(len(v),int(S.median(v))) for k,v in sorted(g.items())})
