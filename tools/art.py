#!/usr/bin/env python3
"""art.py: icon and launcher pictures from the game's own film and title, taken with the PC test program from the user's disc (tools/run.sh fs).
The results in symbian/data are the game's art: only for the user's own package, never to be published with the code."""
import os, struct
from PIL import Image, ImageDraw, ImageChops
R=os.path.join(os.path.dirname(os.path.abspath(__file__)),'..'); D=R+'/symbian/data/'; shot=lambda d,n:Image.open(R+'/build/run/%s/s%05d.ppm'%(d,n)).convert('RGB')
def save565(im,name):
    w,h=im.size; p=[[float(v) for v in c] for c in im.getdata()]; out=bytearray()
    for y in range(h):
        for x in range(w):
            c=p[y*w+x]; q=[]
            for k,n in enumerate((31,63,31)):
                v=max(0,min(255,c[k])); i=int(v*n/255+.5); q.append(i); e=v-i*255/n
                for dx,dy,f in ((1,0,7/16),(-1,1,3/16),(0,1,5/16),(1,1,1/16)):
                    if 0<=x+dx<w and y+dy<h: p[(y+dy)*w+x+dx][k]+=e*f
            out+=struct.pack('<H',q[0]<<11|q[1]<<5|q[2])
    open(D+name,'wb').write(out)
def shade(im,f):
    im=im.copy(); p=im.load(); w,h=im.size
    for y in range(h):
        for x in range(w): k=f(x/w,y/h); p[x,y]=tuple(int(v*k) for v in p[x,y])
    return im
t=shot('fs',690).crop((20,0,319,224)).resize((320,240),Image.LANCZOS)
l=shot('fs',300).crop((52,42,272,120)); m=l.convert('L').point(lambda v:max(0,min(255,(v-40)*4)))
def dark(x,y):                                    # the menu stands on the right below the top quarter
    a=min(1,max(0,(x*320-128)/26)); b=min(1,max(0,(y*240-50)/22)); return (1-.84*a*b)*(1 if y>.3 else .55+.45*y/.3)
a=shade(t,dark); b=shade(t,lambda x,y:.2); w=150; h=l.height*w//l.width; a.paste(l.resize((w,h),Image.LANCZOS),(320-w-8,6),m.resize((w,h),Image.LANCZOS))
save565(a,'ui0.bin'); save565(b,'ui1.bin'); a.save(R+'/build/ui0.png'); b.save(R+'/build/ui1.png')
n=68; S=4; ic=shot('fs',690).crop((10,0,220,210)).resize((n,n),Image.LANCZOS)
m=Image.new('L',(n*S,n*S)); ImageDraw.Draw(m).rounded_rectangle((S,S,(n-1)*S-1,(n-1)*S-1),11*S,fill=255); m=m.resize((n,n),Image.LANCZOS)
ic.save(D+'icon.bmp'); m.save(D+'icon_mask.bmp'); ic.resize((240,240),Image.NEAREST).save(R+'/build/icon.png')
