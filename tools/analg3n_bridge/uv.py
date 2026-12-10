import cv2, numpy as np, sys
im = cv2.imread(sys.argv[1])  # BGR
ref = {'W':(1,1,1),'Y':(1,1,0),'C':(0,1,1),'G':(0,1,0),'M':(1,0,1),'R':(1,0,0),'B':(0,0,1)}
def uv(r,g,b):
    y=.299*r+.587*g+.114*b; return y,(b-y)*.492,(r-y)*.877
names='WYCGMRB'
x0=92; w=(558-92)/7
print("bar  measured(Y,U,V,ang,mag)   expected(ang,mag)  d_ang")
for i,n in enumerate(names):
    xc=int(x0+w*(i+.5)); p=im[150:300, xc-15:xc+15].reshape(-1,3).mean(0)/255.
    b,g,r=p; y,u,v=uv(r,g,b); a=np.degrees(np.arctan2(v,u)); m=np.hypot(u,v)
    er,eg,eb=ref[n]; ey,eu,ev=uv(er*.75,eg*.75,eb*.75); ea=np.degrees(np.arctan2(ev,eu)); em=np.hypot(eu,ev)
    print(n, "%.2f %.3f %.3f %7.1f %.3f | %7.1f %.3f | %7.1f"%(y,u,v,a,m,ea,em,((a-ea+180)%360-180) if m>.03 else 0))
