"""parts.py RAM: the body parts of both fighters: hidden, model, number of polygons"""
import struct,sys
m=open(sys.argv[1],'rb').read()
L=lambda a:struct.unpack_from('<I',m,a&0x1fffff)[0]; S=lambda a:struct.unpack_from('<h',m,a&0x1fffff)[0]
for G in (0x40f4,0x41e0):
    o=L(G+0x18); n=m[(G+6)]; print('fighter',m[G:G+16].hex(' '),'objects',hex(o),n)
    for i in range(n if 0<n<80 else 0):
        a=o+i*124; mt=L(a); print(i,'matrix',hex(mt),'pos',[S(a+4+2*k) for k in range(3)],'hide',S(a+12),'polys',[S(a+16+2*k) for k in range(8)],'at',[struct.unpack_from('<i',m,(mt+0x34+4*k)&0x1fffff)[0] for k in range(3)] if mt else '')
# where the polygons of each part are in the drawing list: how many of them were linked (either of the two lists)
P32=lambda a:L(a)
links=set()
for base in (0x1f17e8,0x1f3918):
    p=base+0x1ffc; n=0
    while n<30000:
        links.add(p); w=L(p); n+=1
        if w&0xffffff==0xffffff: break
        p=w&0x1ffffc
    print('list',hex(base),n)
size=[76,92,0,0,0,0,0,0]
for G in (0x40f4,0x41e0):
    o=L(G+0x18)
    for i in range(m[G+6]):
        a=o+i*124; ptr=[L(a+48+4*k)&0x1fffff for k in range(8)]; cnt=[S(a+16+2*k) for k in range(8)]
        out=[]
        for k in range(8):
            if not cnt[k]: out.append('-'); continue
            nx=sorted(x for x in links if ptr[k]<=x<ptr[k]+cnt[k]*140); lim=[q for q in ptr if q>ptr[k]]; e=min(lim) if lim else ptr[k]+cnt[k]*140; h=[x for x in nx if x<e]
            out.append('%d/%d'%(len(h),cnt[k])+('' if not h else ' %x@%d,%d tp%x cl%x'%(m[h[0]+7],S(h[0]+8),S(h[0]+10),struct.unpack_from('<H',m,h[0]+(26 if m[h[0]+7]>=0x34 else 22))[0],struct.unpack_from('<H',m,h[0]+14)[0])))
        print(G,i,[hex(x) for x in ptr[4:6]],out)
