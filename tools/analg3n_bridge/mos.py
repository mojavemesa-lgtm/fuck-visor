import struct,numpy as np,cv2,sys
D=sys.argv[1]; sel=sys.argv[2] if len(sys.argv)>2 else "d2"
d=open(D+"/%s.bin"%sel,"rb").read(); n=len(d)//40
R=[struct.unpack("<10I",d[i*40:i*40+40]) for i in range(n)]
J={}
for l in open(D+"/%s.log"%sel,errors="ignore"):
    if l.startswith("JT "):
        a,b=l.split("|"); f=[int(x) for x in a.split()[1:]]; J[f[0]]=f
P=np.fromfile(D+"/%s.pics"%sel,dtype=np.uint32).reshape(-1,360,640)
idx=sorted(range(len(P)),key=lambda i:(J[R[i][0]][7] if R[i][0] in J else 0))
tiles=[]
for i in idx[:24]:
    im=np.stack([(P[i]&255),(P[i]>>8)&255,(P[i]>>16)&255],-1).astype(np.uint8)
    im=cv2.resize(im,(320,180)); f=J.get(R[i][0])
    t="vo=%d nl=%d nw=%d be=%d"%(f[7]-1000,f[3],f[9],R[i][8]>>16) if f else "?"
    cv2.putText(im,t,(2,12),cv2.FONT_HERSHEY_SIMPLEX,.4,(0,255,255),1); tiles.append(im)
rows=[np.hstack(tiles[r*4:r*4+4]) for r in range(len(tiles)//4)]
cv2.imwrite(D+"/mos2.png",np.vstack(rows[:6]))
