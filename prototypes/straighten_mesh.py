import sys, numpy as np, cv2
from PIL import Image
from scipy.ndimage import gaussian_filter
from scipy.sparse import coo_matrix, vstack
from scipy.sparse.linalg import spsolve
src,dst=sys.argv[1:3]; SM=float(sys.argv[3]) if len(sys.argv)>3 else 6.; C=24; PAD=160
im=Image.open(src).convert("RGB"); A=np.asarray(im); bg=[int(v) for v in np.median(np.concatenate([A[:8].reshape(-1,3),A[:,:8].reshape(-1,3)]),0)]
A=cv2.copyMakeBorder(A,PAD,PAD,PAD,PAD,cv2.BORDER_CONSTANT,value=bg); h,w=A.shape[:2]
TG=np.array([np.arctan(.5),-np.arctan(.5),np.pi/2])
def wrap(d): return np.abs((d+np.pi/2)%np.pi-np.pi/2)
def edges(A):
    g=gaussian_filter(A.astype(float).mean(2),1.2); gy,gx=np.gradient(g); mag=np.hypot(gx,gy)
    a,b,c=[gaussian_filter(v,3) for v in (gx*gx,gy*gy,gx*gy)]
    coh=np.sqrt((a-b)**2+4*c*c)/(a+b+1e-6); th=.5*np.arctan2(2*c,a-b)+np.pi/2
    ys,xs=np.nonzero((mag>np.percentile(mag,90))&(coh>.9)); k=np.random.default_rng(0).permutation(len(xs))[:40000]; return xs[k],ys[k],th[ys[k],xs[k]]
nx,ny=w//C+2,h//C+2; N=nx*ny; idx=np.arange(N).reshape(ny,nx)
GX,GY=np.meshgrid(np.arange(nx)*C,np.arange(ny)*C); V0=np.r_[GX.ravel(),GY.ravel()].astype(float)
def diffs():
    R=[]
    def add(cols,co):
        n=len(cols[0]); r=np.arange(n); R.append(coo_matrix((np.concatenate([np.full(n,c) for c in co]),(np.tile(r,len(co)),np.concatenate(cols))),(n,N)))
    add([idx[:,:-2].ravel(),idx[:,1:-1].ravel(),idx[:,2:].ravel()],[1,-2,1]); add([idx[:-2].ravel(),idx[1:-1].ravel(),idx[2:].ravel()],[1,-2,1])
    s=[idx[:-1,:-1].ravel(),idx[:-1,1:].ravel(),idx[1:,:-1].ravel(),idx[1:,1:].ravel()]; add(s,[1.4,-1.4,-1.4,1.4])
    L2=vstack(R); R.clear(); add([idx[:,:-1].ravel(),idx[:,1:].ravel()],[-1,1]); add([idx[:-1].ravel(),idx[1:].ravel()],[-1,1]); return L2,vstack(R)
L2,L1=diffs(); xs,ys,t=edges(A); i=xs//C; j=ys//C; u=xs/C-i; v=ys/C-j; tu,tv=np.cos(t),np.sin(t)
c00=-tu*(1-v)-tv*(1-u); c10=tu*(1-v)-tv*u; c01=-tu*v+tv*(1-u); c11=tu*v+tv*u   # direction of the moved edge
q=[idx[j,i],idx[j,i+1],idx[j+1,i],idx[j+1,i+1]]; co=[c00,c10,c01,c11]
def direction(V): return np.arctan2(sum(c*V[N+k] for c,k in zip(co,q)),sum(c*V[k] for c,k in zip(co,q)))
I2=lambda M: vstack([coo_matrix((M.data,(M.row,M.col)),(M.shape[0],2*N)),coo_matrix((M.data,(M.row,M.col+N)),(M.shape[0],2*N))])
L2=I2(L2.tocoo()).tocsr(); L1=I2(L1.tocoo()).tocsr(); V=V0.copy()
for tol in (17,15,13,11,9,7,6,5):
    a=direction(V); D=wrap(a[:,None]-TG[None]); cl=D.argmin(1); d=D.min(1); ok=d<np.radians(tol)
    W=np.sqrt(ok*1/(1+(d/np.radians(4))**2))
    # balance the three directions and every region, so dense windows do not outvote the ground line
    cell=(ys//72)*1000+(xs//72)*3+cl; _,inv,n=np.unique(cell,return_inverse=True,return_counts=True); W/=np.sqrt(n[inv]/8+1)
    nxv,nyv=-np.sin(TG[cl]),np.cos(TG[cl]); r=np.arange(len(xs))
    E=coo_matrix((np.concatenate([W*c*nxv for c in co]+[W*c*nyv for c in co])/C,(np.tile(r,8),np.concatenate(q+[k+N for k in q]))),(len(xs),2*N)).tocsr()
    # edges keep their length, otherwise shrinking everything would count as a good fit
    sg=np.where(np.cos(t-TG[cl])<0,-1.,1.); lx,ly=sg*np.cos(TG[cl]),sg*np.sin(TG[cl]); LW=.25*W
    F=coo_matrix((np.concatenate([LW*c*lx for c in co]+[LW*c*ly for c in co])/C,(np.tile(r,8),np.concatenate(q+[k+N for k in q]))),(len(xs),2*N)).tocsr()
    M=400*C*C*(E.T@E+F.T@F)/1+SM*300*(L2.T@L2)+.02*(L1.T@L1)
    rhs=.02*(L1.T@(L1@V0))+400*C*C*(F.T@LW)
    M=M+1e-6*coo_matrix((np.ones(2*N),(np.arange(2*N),np.arange(2*N)))); V=spsolve(M.tocsc(),rhs+1e-6*V0)
d0=wrap(t[:,None]-TG[None]).min(1); d1=wrap(direction(V)[:,None]-TG[None]).min(1)
print("edges within 2 deg: %.0f%% -> %.0f%%"%(100*(d0<.035).mean(),100*(d1<.035).mean()),end="  ")
D=[cv2.resize((V-V0)[k*N:(k+1)*N].reshape(ny,nx).astype(np.float32),None,fx=1,fy=1) for k in (0,1)]
X,Y=np.meshgrid(np.arange(w,dtype=np.float32),np.arange(h,dtype=np.float32)); sx,sy=X.copy(),Y.copy()
for _ in range(60):
    mx,my=sx/C,sy/C; dx=cv2.remap(D[0],mx,my,cv2.INTER_LINEAR,borderMode=cv2.BORDER_REPLICATE); dy=cv2.remap(D[1],mx,my,cv2.INTER_LINEAR,borderMode=cv2.BORDER_REPLICATE)
    sx=.5*sx+.5*(X-dx); sy=.5*sy+.5*(Y-dy)
print("max shift %.0f px"%np.abs(V-V0).max())
Image.fromarray(cv2.remap(A,sx,sy,cv2.INTER_CUBIC,borderMode=cv2.BORDER_CONSTANT,borderValue=bg)).save(dst)
