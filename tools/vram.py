"""vram.py FILE OUT.png [X Y W H MODE CLUTX CLUTY]: picture of a dump of the picture memory (VRAM=file); mode 4 or 8 bits with the colours at CLUTX, CLUTY"""
import sys,struct; from PIL import Image
v=struct.unpack('<%dH'%(1024*512),open(sys.argv[1],'rb').read()); c=lambda p:((p&31)<<3,(p>>5&31)<<3,(p>>10&31)<<3); a=[int(x) for x in sys.argv[3:]]
if not a: o=Image.new('RGB',(1024,512)); o.putdata([c(p) for p in v])
else:
    x,y,w,h,m,cx,cy=a; k=16//m; o=Image.new('RGB',(w*k,h)); o.putdata([c(v[cy*1024+cx+(v[(y+j)*1024+x+i//k]>>(i%k*m)&((1<<m)-1))]) for j in range(h) for i in range(w*k)])
o.save(sys.argv[2])
