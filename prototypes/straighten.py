import sys, numpy as np
from PIL import Image
from scipy.ndimage import gaussian_filter
from scipy.optimize import least_squares, minimize
src,dst=sys.argv[1:3]
im=Image.open(src).convert("RGB"); A=np.asarray(im).astype(float); g=gaussian_filter(A.mean(2),1.2)
gy,gx=np.gradient(g); mag=np.hypot(gx,gy); h,w=g.shape
# coherence: keep points on straight edges only
Jxx,Jyy,Jxy=[gaussian_filter(v,3) for v in (gx*gx,gy*gy,gx*gy)]
coh=np.sqrt((Jxx-Jyy)**2+4*Jxy**2)/(Jxx+Jyy+1e-6)
th=0.5*np.arctan2(2*Jxy,Jxx-Jyy)+np.pi/2   # edge tangent
ys,xs=np.nonzero((mag>np.percentile(mag,88))&(coh>.85))
rng=np.random.default_rng(0); k=rng.permutation(len(xs))[:30000]; xs,ys=xs[k],ys[k]; t=th[ys,xs]
s=max(w,h)/2; X=(xs-w/2)/s; Y=(ys-h/2)/s; dx,dy=np.cos(t),np.sin(t)
targets=np.array([np.arctan(.5),-np.arctan(.5),np.pi/2])
def Hm(p): # p: lean, keystone, then y scale and slope
    K=np.array([[1,p[0],0],[0,1,0],[0,p[1],1]]); return np.array([[1,0,0],[p[3],1+p[2],0],[0,0,1]])@K
def ang(p):
    H=Hm(p); W=H[2,0]*X+H[2,1]*Y+1; U=H[0,0]*X+H[0,1]*Y; V=H[1,0]*X+H[1,1]*Y
    dW=H[2,0]*dx+H[2,1]*dy; du=(H[0,0]*dx+H[0,1]*dy)*W-U*dW; dv=(H[1,0]*dx+H[1,1]*dy)*W-V*dW
    return np.arctan2(dv,du)
def diff(a): 
    d=a[:,None]-targets[None]; return np.abs((d+np.pi/2)%np.pi-np.pi/2).min(1)
def wrap(d): return np.abs((d+np.pi/2)%np.pi-np.pi/2)
def fit(f,n):
    p=np.zeros(n)
    for sig in (.2,.12,.07,.04,.025): p=minimize(f,p,args=(sig,),method="Nelder-Mead",options=dict(maxiter=3000,xatol=1e-5,fatol=1e-7,initial_simplex=np.vstack([p]+[p+np.eye(n)[i]*.08 for i in range(n)]))).x
    return p
V=wrap(t-np.pi/2)<np.radians(17)           # upright edges decide lean and keystone
fv=lambda p,sg:-np.exp(-(wrap(ang([p[0],p[1],0,0])-np.pi/2)[V]/sg)**2).mean()+.05*np.sum(p**2)
v=fit(fv,2)
def fw(p,sg):                              # both wall directions count equally
    a=ang([v[0],v[1],p[0],p[1]])[~V]; return -sum(np.exp(-(wrap(a-x)/sg)**2).mean()/(.1+np.exp(-(wrap(a-x)/.2)**2).mean()) for x in targets[:2])+.1*np.sum(p**2)
p=np.concatenate([v,fit(fw,2)])
for n,q in (("before",np.zeros(4)),("after",p)):
    a=ang(q); d=diff(a); print(n,"edges within 2 deg of 2:1 grid: %.0f%%"%(100*(d<np.radians(2)).mean()))
H=Hm(p); c=np.array([[-w/2/s,-h/2/s,1],[w/2/s,-h/2/s,1],[w/2/s,h/2/s,1],[-w/2/s,h/2/s,1]]).T; q=H@c; q=q[:2]/q[2]
lo=q.min(1); hi=q.max(1); sc=max(w,h)/max((hi-lo)); OW,OH=[int(v) for v in np.ceil((hi-lo)*sc)]
T=np.array([[1/s,0,-w/2/s],[0,1/s,-h/2/s],[0,0,1]]); R=np.array([[sc,0,-lo[0]*sc],[0,sc,-lo[1]*sc],[0,0,1]])
M=np.linalg.inv(R@H@T); M/=M[2,2]
bg=tuple(int(v) for v in np.median(np.concatenate([A[:8].reshape(-1,3),A[:,:8].reshape(-1,3)]),0))
im.transform((OW,OH),Image.PERSPECTIVE,M.ravel()[:8],Image.BICUBIC,fillcolor=bg).save(dst); print(np.round(p,3),(OW,OH))
