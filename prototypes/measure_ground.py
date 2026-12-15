import sys,numpy as np
from PIL import Image
for f in sys.argv[1:]:
    a=np.asarray(Image.open(f).getchannel("A"))>128; xs=np.nonzero(a.any(0))[0]; b=(a.shape[0]-1-a[::-1].argmax(0))[xs]; m=xs[b>=b.max()-1].mean(); o=[]
    for s in (-1,1):
        k=(s*(xs-m)>6)&(s*(xs-m)<.93*(s*((xs[-1] if s>0 else xs[0])-m))); X,Y=xs[k].astype(float),b[k].astype(float); best=(0,0)
        for th in np.radians(np.arange(10,45,.1)):
            r=Y+s*np.tan(th)*X; h=np.histogram(r,np.arange(r.min(),r.max()+3,2.))[0].max()
            if h>best[0]: best=(h,np.degrees(th))
        o.append(best[1])
    print(f,"left %.1f right %.1f corner %.1f"%(*o,180-sum(o)))
