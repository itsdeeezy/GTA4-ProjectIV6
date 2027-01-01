import numpy as np,sys
from PIL import Image
Image.MAX_IMAGE_PIXELS=None
import sys;D=sys.argv[1].rstrip('/')+'/'
c=Image.open(D+'nasa/lroc_color_poles_2k.tif').convert('RGB').resize((1024,512),Image.LANCZOS)
h=np.array(Image.open(D+'nasa/ldem_4_uint.tif').convert('L')).astype(np.float32);print('height',h.shape,h.min(),h.max())
h=np.array(Image.fromarray(h).resize((1024,512),Image.LANCZOS));a=(h-h.min())/(h.max()-h.min())
o=np.dstack([np.array(c),np.uint8(a*255+.5)]);open(D+'moon.bin','wb').write(o.tobytes())
# a test: the near side (longitude 0 in the middle of the map), a gibbous moon
S=900;y,x=np.mgrid[1:-1:S*1j,-1:1:S*1j];r2=x*x+y*y;z=np.sqrt(np.clip(1-r2,0,1));lon=np.arctan2(x,z);lat=np.arcsin(np.clip(y,-1,1))
u=((lon/(2*np.pi)+.5)*1024).astype(int)%1024;v=np.clip(((.5-lat/np.pi)*512).astype(int),0,511)
km=a*19.9;gx=(np.roll(km,-1,1)-np.roll(km,1,1))/2;gy=(np.roll(km,-1,0)-np.roll(km,1,0))/2;cell=2*np.pi*1737.4/1024
k=6.;n=np.dstack([x,y,z]);e=np.dstack([np.cos(lon),0*lon,-np.sin(lon)]);nn=np.dstack([-np.sin(lat)*np.sin(lon),np.cos(lat),-np.sin(lat)*np.cos(lon)])
n=n-e*(gx[v,u]*k/cell/np.maximum(.2,np.cos(lat)))[...,None]+nn*(gy[v,u]*k/cell)[...,None];n/=np.linalg.norm(n,axis=2,keepdims=True)
s=np.array([.8,.15,.58]);s/=np.linalg.norm(s);mu=np.clip((n*s).sum(2),0,1);ls=2*mu/(mu+np.maximum(z,.05))      # Lommel-Seeliger: no dark rim, as the real moon
col=(o[v,u,:3]/255.)**2.2*(ls*1.5+.006*np.array([.8,.95,1.2]).mean())[...,None]*(r2<1)[...,None];Image.fromarray(np.uint8(np.clip(col*2,0,1)**(1/2.2)*255)).save(D+'moon.png')
