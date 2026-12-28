"""MIPS -> C for a game's program and all its overlays.  rec.py <games/NAME> <folder with the disc's files> <engine/src> <out dir>
Reads games/NAME/game.json. The library's functions are found by psyqid.py. Functions named in H(name) (engine or game.c) or HA(address) (game.c) are not translated: calls go to h_name.
HW(address), ROUTE(address): a replacement that may call the translated one, f_address."""
import sys,struct,collections,re,os,glob,json
sys.path.insert(0,os.path.dirname(os.path.abspath(__file__)))
import psyqid
game,disc,src,out=sys.argv[1:5]
G=json.load(open(game+'/game.json')); X=lambda k,d=0:int(G[k],16) if k in G else d
RA=0x03e00008
s16=lambda x:(x&0xffff)-((x&0x8000)<<1)
VALID0={0,2,3,4,6,7,8,9,12,13,16,17,18,19,24,25,26,27,32,33,34,35,36,37,38,39,42,43}
VALIDI={1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,18,32,33,34,35,36,37,38,40,41,42,43,46,50,58}
def okw(w): return (w&63) in VALID0 if w>>26==0 else (w>>26) in VALIDI
def isbr(w): return w>>26 in(1,4,5,6,7)
srcs=[src+'/rt.c',src+'/'+G['disc']+'.c']+[src+'/../'+x for x in G.get('more',[])]+sorted(glob.glob(game+'/*.c'))
code='\n'.join(l for f in srcs for l in open(f).read().split('\n') if not l.startswith('#define'))
hle=set(re.findall(r'\bHA?\((\w+)\)',code))
_,rows,_,_,_=psyqid.identify(disc+'/'+G['exe']); at={}
for a,n,k,nm,ob,how in rows:
    if ':' not in nm:
        for x in nm.split('|'):
            if k!='~' or x in hle: at.setdefault(x,a)
names={};hl={}
for a,n,k,nm,ob,how in rows:
    if k not in 'F?~' or 0<n<8 or nm.startswith('gte_'): continue
    c=[x for x in nm.split('|') if x in hle]
    if k!='~': names[a]=c[0] if c else nm.split('|')[0]
    if c: hl[a]=names[a]=c[0]
for a,nm in G.get('names',{}).items():      # what the recogniser cannot know, or gets wrong
    a=int(a,16); names[a]=nm; at[nm]=a; hl.pop(a,None)
    if nm in hle: hl[a]=nm
for a in G.get('keep',[]): hl.pop(int(a,16),None)
for h in hle:
    if re.fullmatch('8[0-9a-f]{7}',h): hl[int(h,16)]=h
own={int(h,16) for h in re.findall(r'\b(?:HW|ROUTE2?)\((8[0-9a-f]{7})\b',code)}
print('replaced:',len(hl),' '.join('%x=%s'%x for x in sorted(hl.items())))
class Img:
    def __init__(s,tag,path,skip,base,textend=None):
        b=open(path,'rb').read()[skip:]; s.b=b[:len(b)//4*4]; s.W=struct.unpack('<%dI'%(len(s.b)//4),s.b)
        s.tag=tag;s.base=s.start=base;s.end=base+len(s.b);s.textend=textend or s.end;s.entries=set();s.F={};s.tabs=0;s.dyn=[];s.ld=0
    def rd(s,a): return s.W[(a-s.base)>>2]
    def inn(s,a): return s.start<=a<s.textend and a&3==0
E=psyqid.Exe(disc+'/'+G['exe'])
exe=Img('f',disc+'/'+G['exe'],2048,E.base,X('textend',E.base+len(E.b)))
exe.start=X('textstart',E.base)
ovs=[]
for o in G.get('overlays',[]): ovs.append(Img('o'+o['name'],disc+'/'+o['file'],0,int(o['base'],16)))
special={(k.split(':')[0],int(k.split(':')[1],16)):v for k,v in G.get('replace',{}).items()}       # "o0:80088b7c": "film" = h_film
HWK=0x80000000|X('hwbase')
def table(I,a):
    r=I.rd(a)>>21&31; lo=None;n=None
    for k in range(1,30):
        p=a-4*k
        if not I.inn(p): break
        w=I.rd(p);o=w>>26
        if lo is None and o==35 and (w>>16&31)==r: lo=(s16(w),w>>21&31)
        if o==11 and n is None: n=w&0xffff
    if lo is None: return None
    free=n is None; n=n or 0
    for k in range(1,16):
        p=a-4*k
        if not I.inn(p): break
        w=I.rd(p)
        if w>>26==15:
            h=(w&0xffff)<<16; rr=w>>16&31; add=0
            for q in range(p+4,a,4):
                v=I.rd(q)
                if v>>26==9 and (v>>21&31)==rr: add=s16(v); break
            t=h+add+lo[0]
            if free:
                while I.base<=t+4*n<I.end and I.inn(I.rd(t+4*n)) and abs(I.rd(t+4*n)-a)<0x4000: n+=1
                if n<2: return None
            if I.base<=t<I.end and t+4*n<=I.end and all(I.inn(I.rd(t+4*i)) for i in range(n)): return [I.rd(t+4*i) for i in range(n)]
    # the table's address was put into a register far above (GsSortObject4)
    for k in range(1,6):
        w=I.rd(a-4*k)
        if w>>26==0 and (w&63)==33:
            for rr in {w>>21&31,w>>16&31}-{0}:
                for q in range(a-4*k,a-4*400,-4):
                    v=I.rd(q)
                    if v>>26==9 and (v>>16&31)==rr and (v>>21&31)!=29:
                        r2=v>>21&31
                        for z in range(q-4,q-80,-4):
                            y=I.rd(z)
                            if y>>26==15 and (y>>16&31)==r2:
                                t=((y&0xffff)<<16)+s16(v)+lo[0]
                                if I.base<=t<I.end and all(I.inn(I.rd(t+4*i)) for i in range(n)): return [I.rd(t+4*i) for i in range(n)]
                                break
                        break
            break
    return None
def looks(I,a):       # the start of a function: a stack frame, or right after another function's end
    if not I.inn(a) or a<I.base+8: return False
    w=I.rd(a)
    if w==0 or not okw(w): return False
    if w>>16==0x27bd and w&0x8000: return True
    a-=4
    if I.rd(a-4)==RA: return True
    while a-4>I.base and I.rd(a)==0: a-=4
    return I.rd(a-4)==RA or I.rd(a)==RA
def back(I,a,r,e=None):      # was ra put into it? With e: anywhere since the function's start, also before a return in between (broar: 8018cbe0)
    for k in range(1,400):
        p=a-4*k
        if not I.inn(p) or (I.rd(p)==RA if e is None else p<e): return False
        w=I.rd(p)
        if w>>26==0 and (w&63) in (32,33,37) and (w>>11&31)==r: return {w>>21&31,w>>16&31}=={0,31}
    return False
class Fn: pass
def walk(I,e):
    f=Fn();f.seen=set();f.lab=set();f.calls=set();f.tabs={};f.back=set();f.ptr=set();st=[e]
    while st:
        a=st.pop();hi={}
        while I.inn(a) and a not in f.seen:
            w=I.rd(a)
            if not okw(w): return None
            f.seen.add(a);o=w>>26;fn=w&63
            if (isbr(w) or o in(2,3) or o==0 and fn in(8,9)) and I.inn(a+4) and not okw(I.rd(a+4)): return None      # data that looks like a branch
            if o==15: hi[w>>16&31]=(w&0xffff)<<16
            elif o==9 and (w>>21&31) in hi: f.ptr.add((hi[w>>21&31]+s16(w))&0xffffffff)
            if isbr(w):
                t=a+4+s16(w)*4; f.seen.add(a+4)
                if o==1 and (w>>16&31)&16: f.calls.add(t)
                else: f.lab.add(t); st.append(t)
                a+=8; f.lab.add(a); continue
            if o==2:
                t=(a&0xf0000000)|(w&0x3ffffff)<<2; f.seen.add(a+4)
                if e<=t<e+0x8000 and I.inn(t) and not any(x in I.entries for x in range(e+4,t+4,4)): f.lab.add(t); st.append(t)
                else: f.calls.add(t)
                break
            if o==3: f.calls.add((a&0xf0000000)|(w&0x3ffffff)<<2); f.seen.add(a+4); a+=8; f.lab.add(a); continue
            if o==0 and fn==9: f.seen.add(a+4); a+=8; f.lab.add(a); continue
            if o==0 and fn==8:
                f.seen.add(a+4)
                if w!=RA:
                    if back(I,a,w>>21&31): f.back.add(a); break
                    T=table(I,a)
                    if T: f.tabs[a]=T; f.lab|=set(T); st+=T
                    elif back(I,a,w>>21&31,e): f.back.add(a)
                    else: I.dyn.append(a)
                break
            a+=4
    for a in f.seen:
        w=I.rd(a)
        if w>>26==2: f.lab.add((a&0xf0000000)|(w&0x3ffffff)<<2)
        # delay slot of a load: on the console the next instruction still sees the old value
        if w>>26 in(32,33,35,36,37) and a+4 in f.seen:
            t=w>>16&31;v=I.rd(a+4);vo=v>>26
            if t and vo not in(2,3,15) and ((v>>21&31)==t or (vo in(0,4,5,40,41,43) and (v>>16&31)==t)): I.ld+=1; loads.append((I.tag,hex(a)))
    return f
loads=[]
def jals(I):
    for w in I.W:
        if w>>26==3: yield 0x80000000|(w&0x3ffffff)<<2
exe.entries|={int(a,16) for a in re.findall(r'\bf_(8[0-9a-f]{7})\b',code) if exe.inn(int(a,16))}      # what game.c calls itself
exe.entries|={E.pc}|{int(a,16) for a in G.get('entries',[])}
exe.entries|={a for a in names if exe.inn(a) and exe.rd(a)!=0 and okw(exe.rd(a))}      # some of Sony's functions are only reached through tables
for I in ovs:
    for t in jals(I):
        if I.inn(t) and okw(I.rd(t)): I.entries.add(t)
    for w in I.W:
        if looks(I,w): I.entries.add(w)
# what the program calls in the overlay area is called by address
for t in jals(exe):
    for I in ovs:
        if I.inn(t) and looks(I,t): I.entries.add(t)
for w in exe.W:
    if looks(exe,w): exe.entries.add(w)
allI=[exe]+ovs
PAGES=range(E.base>>16,(max(I.end for I in allI)>>16)+2)
# addresses put together by lui and addiu, also in delay slots: starts of tasks and callbacks
for I in allI:
    n=(min(I.textend,I.end)-I.base)//4
    for k in range(n):
        w=I.W[k]
        if w>>26!=15 or (w&0xffff)not in PAGES: continue
        r=w>>16&31
        for v in I.W[k+1:min(k+24,n)]:
            if v>>26 in(8,9) and (v>>21&31)==r:
                t=(((w&0xffff)<<16)+s16(v))&0xffffffff; J=exe if exe.inn(t) else I
                if looks(J,t): J.entries.add(t)
            if v>>26==15 and (v>>16&31)==r: break
for _ in range(60):
    new=0
    for I in allI:
        for e in list(I.entries):
            if e in I.F: continue
            if I is exe and e in hl: I.F[e]=None; continue
            f=I.F[e]=walk(I,e);new+=1
            if not f: continue
            for t in f.calls|{p for p in f.ptr if looks(exe if exe.inn(p) else I,p)}:
                if I.inn(t): I.entries.add(t)
                elif exe.inn(t): exe.entries.add(t)
    if not new: break
# Whatever lies right behind the end of a function and belongs to none so far is a function too: the start of a task whose address is put together across a branch
# (80048a98: the players stood still), or something only a table knows
def grow():
    while 1:
        new=0
        for I in allI:
            for e in list(I.entries):
                if e in I.F: continue
                if I is exe and e in hl: I.F[e]=None; continue
                f=I.F[e]=walk(I,e);new+=1
                if not f: continue
                for t in f.calls|{p for p in f.ptr if looks(exe if exe.inn(p) else I,p)}:
                    if I.inn(t): I.entries.add(t)
                    elif exe.inn(t): exe.entries.add(t)
        if not new: return
swept=[]
hs=sorted(hl)
def sweep(I):
    cov=set()
    for e,f in I.F.items():
        if f: cov|=f.seen
    a=I.base+8; end=min(I.textend,I.end)
    while a<end:
        if I.rd(a-8)==RA:
            t=a
            while t<end and I.rd(t)==0: t+=4
            if t<end and t not in cov and t not in I.entries and okw(I.rd(t)):
                f=walk(I,t)
                if f and any(I.rd(x)==RA or I.rd(x)>>26==2 for x in f.seen if I.inn(x)): swept.append((I.tag,t)); I.entries.add(t); cov|=f.seen
        a+=4
for I in allI: sweep(I)
grow()
# addresses the program puts together (lui, addiu) or keeps in tables, that lie in no function so far, but where code begins that runs to a return: a callback behind data, which starts without a stack frame (broar: 8005bde0)
ptrs=[]
def pointed():
    for I in allI:
        cov=set().union(*[f.seen for f in I.F.values() if f]); c=set(); n=(min(I.textend,I.end)-I.base)//4
        for k in range(n):
            w=I.W[k]
            if w>>26==15 and (w&0xffff) in PAGES:
                r=w>>16&31
                for v in I.W[k+1:min(k+24,n)]:
                    if v>>26 in(8,9) and (v>>21&31)==r: c.add((((w&0xffff)<<16)+s16(v))&0xffffffff)
                    if v>>26==15 and (v>>16&31)==r: break
        for w in I.W: c.add(w)
        for t in sorted(c):
            if not I.inn(t) or t in cov or t in I.entries or t in hl: continue
            q=[I.rd(t+4*k) for k in range(4) if I.inn(t+4*k)]
            if len(q)<4 or not all(q[:2]) or not all(okw(x) for x in q) or len(set(q))<3: continue
            f=walk(I,t)
            if f and any(I.rd(x)==RA for x in f.seen if I.inn(x)): ptrs.append('%s:%x'%(I.tag,t)); I.entries.add(t); cov|=f.seen
pointed(); grow()
print('found by address:',len(ptrs),*ptrs)
print('found by the sweep:',len(swept),' '.join('%s:%x'%x for x in swept))
def R(n): return 'c->r[%d]'%n if n else '0u'
MASKED={int(a,16) for a in G.get('masked',[])}        # these are given address 0, which can be read and written on the console
LIVE={int(a,16) for a in G.get('live',[])}            # instructions the program itself writes new numbers into: these are read from its memory
LIVEB={int(a,16) for a in G.get('livebranch',[])}      # blez that the program turns into bgez and back
def op(a,w):
    o=w>>26;s,t,d,h,f=w>>21&31,w>>16&31,w>>11&31,w>>6&31,w&63
    S,T=R(s),R(t);im=s16(w);u=w&0xffff;A=('%s%+d'%(S,im) if im else S) if s else '%uu'%(im&0xffffffff)
    if w==0: return ''
    if a in LIVE:
        i='L16S(0x%xu)'%a; q={8:f'{S}+{i}',9:f'{S}+{i}',12:f'{S}&L16(0x{a:x}u)',15:f'L16(0x{a:x}u)<<16'}
        return f'{R(t)}={q[o]};'
    if o==0:
        x={0:f'{T}<<{h}' if h else T,2:f'{T}>>{h}',3:f'(u32)((s32){T}>>{h})',4:f'{T}<<({S}&31)',6:f'{T}>>({S}&31)',7:f'(u32)((s32){T}>>({S}&31))',
           16:'c->hi',18:'c->lo',32:f'{S}+{T}',33:f'{S}+{T}',34:f'{S}-{T}',35:f'{S}-{T}',36:f'{S}&{T}',37:f'{S}|{T}',38:f'{S}^{T}',39:f'~({S}|{T})',
           42:f'(s32){S}<(s32){T}',43:f'{S}<{T}'}.get(f)
        if x: return f'{R(d)}={x};' if d else ''
        return {17:f'c->hi={S};',19:f'c->lo={S};',24:f'MULT({S},{T});',25:f'MULTU({S},{T});',26:f'DIV({S},{T});',27:f'DIVU({S},{T});',12:f'BRK(0x{a:x}u);',13:f'BRK(0x{a:x}u);'}[f]
    k=u<<16
    if u in(0x1f80,0x9f80): k=HWK        # scratchpad and chip registers lie in the unused first 64 KB of the console's memory, but not at address 0: the game follows empty pointers and has to find zeros there
    if s and im and(im>0 or s==29) and o in(32,33,35,36,37,40,41,43,50,58):      # several fields of one thing: its place in the memory is worked out once
        W_={32:'(u32)L8S_',33:'(u32)L16S_',35:'L32_',36:'L8_',37:'L16_',50:'L32_'}.get(o)
        if o==50: return f'GTE_D{t}(L32_({S},{im}));'
        if W_: return f'{R(t)}={W_}({S},{im});' if t else ''
        return {40:'S8_',41:'S16_',43:'S32_',58:'S32_'}[o]+f'({S},{im},{T if o!=58 else "GTE_RD%d()"%t});'
    x={8:f'{S}+{im}',9:f'{S}+{im}',10:f'(s32){S}<{im}',11:f'{S}<(u32){im}',12:f'{S}&{u}',13:f'{S}|{u}',14:f'{S}^{u}',15:f'0x{k:x}u',
       32:f'(u32)L8S({A})',33:f'(u32)L16S({A})',35:f'L32({A})',36:f'L8({A})',37:f'L16({A})',34:f'LWL({A},{T})',38:f'LWR({A},{T})'}.get(o)
    if x: return f'{R(t)}={x};' if t else ''
    x={40:f'S8({A},{T});',41:f'S16({A},{T});',43:f'S32({A},{T});',42:f'SWL({A},{T});',46:f'SWR({A},{T});'}.get(o)
    if x: return x
    if o==50: return f'GTE_D{t}(L32({A}));'
    if o==58: return f'S32({A},GTE_RD{t}());'
    if o==18:
        if w>>25&1: return f'GTE_CMD(0x{w&0x1ffffff:07x});'
        return {0:f'{R(t)}=GTE_RD{d}();' if t else '',2:f'{R(t)}=GTE_RC({d});' if t else '',4:f'GTE_D{d}({T});',6:f'GTE_C({d},{T});'}.get(s,'BRK(0);')
    if o==16: return f'{R(t)}=0;' if s==0 and t else ''
    raise SystemExit(hex(w))
def fname(I,t):
    if (I.tag,t) in special: return 'h_'+special[I.tag,t]
    if t in hl: return 'h_'+hl[t]
    if t in own: return f'h_{t:08x}'
    if I.inn(t) and I.F.get(t): return f'{I.tag}_{t:08x}'
    if exe.inn(t) and exe.F.get(t): return f'f_{t:08x}'
    return None
SLOTS=[]; WAITS=[]
def waits(I,x,a):      # a loop from x to the branch a that neither stores nor calls and always looks at the same places: it waits for an interrupt. 1: nothing else in it, 2: it also counts
    if not a-0x60<=x<=a: return 0
    wr={};loads=[];cnt=False
    for p in list(range(x,a,4))+[a+4]:
        w=I.rd(p);o=w>>26;s,t=w>>21&31,w>>16&31
        if o in(1,2,3,4,5,6,7) or o>=40 or o in(16,18) or o==0 and w&63 in(8,9): return 0
        if o==0:
            d=w>>11&31
            if w and d in(s,t) and d: cnt=True
            if w: wr.setdefault(d,set()).add('a')
        elif 8<=o<16:
            if o!=15 and s==t: cnt=True
            wr.setdefault(t,set()).add('l' if o==15 else 'a')
        elif 32<=o<40:
            if s==t and s not in wr: return 0
            loads.append(s);wr.setdefault(t,set()).add('l')
    if not loads or any('a' in wr.get(r,()) for r in loads): return 0
    WAITS.append(a); return 2 if cnt else 1
def gen(I,e,decl):
    f=I.F[e];L=[];order=sorted(f.seen);slot=set()
    def call(t):
        n=fname(I,t)
        if n: decl.add(n); return n+'(c);'
        return f'DYN(c,0x{t:08x}u);'
    if order[0]!=e: L.append(f'goto L_{e:08x};'); f.lab.add(e)
    for a in order:
        if a in f.lab: L.append(f'L_{a:08x}:;')
        if a in slot and a not in f.lab: continue
        w=I.rd(a);o=w>>26;fn=w&63;nx=a+4
        if not(isbr(w) or o in(2,3) or o==0 and fn in(8,9)):
            L.append(op(a,w))
            if nx not in f.seen: L.append(call(nx)+'return;')
            continue
        if not I.inn(nx) or isbr(I.rd(nx)) or I.rd(nx)>>26 in(2,3): L.append(f'BRK(0x{a:x}u);'); continue
        D=op(nx,I.rd(nx));slot.add(nx);s,t=w>>21&31,w>>16&31
        def go(x): return f'goto L_{x:08x};' if x in f.seen else call(x)+'return;'
        if isbr(w):
            S=R(s);x=a+4+s16(w)*4
            cc={4:f'{S}=={R(t)}',5:f'{S}!={R(t)}',6:f'(s32){S}<=0',7:f'(s32){S}>0',1:f'(s32){S}>=0' if t&1 else f'(s32){S}<0'}[o]
            if a in LIVEB: assert o==6; cc=f'L32(0x{a:x}u)>>26==6?(s32){S}<=0:(s32){S}>=0'
            z=waits(I,x,a) if x in f.seen and I is exe and not(o==1 and t&16) else 0
            if x==a and not D: L.append(f'if({cc})BRK(0x{a:x}u);')
            elif z: L.append(f'{{int q={cc};{D}if(q){{{"SPIN()" if z==1 else "SPINP()"};{go(x)}}}}}')
            elif o==1 and t&16: L.append(f'{{int q={cc};c->r[31]=0x{a+8:x}u;{D}if(q){{{call(x)}}}}}')
            elif D: L.append(f'{{int q={cc};{D}if(q){{{go(x)}}}}}')
            else: L.append(f'if({cc}){{{go(x)}}}')
        elif o==2: L.append(D+go((a&0xf0000000)|(w&0x3ffffff)<<2))
        elif o==3: L.append(f'c->r[31]=0x{a+8:x}u;{D}{call((a&0xf0000000)|(w&0x3ffffff)<<2)}')
        elif fn==9: L.append(f'{{u32 q={R(s)};{R(w>>11&31)}=0x{a+8:x}u;{D}DYN(c,q);}}')
        elif w==RA or a in f.back: L.append(D+'return;')
        elif a in f.tabs: L.append(f'{{u32 q={R(s)};{D}switch(q){{'+''.join(f'case 0x{x:x}u:goto L_{x:08x};' for x in sorted(set(f.tabs[a])))+f'default:BRK(0x{a:x}u);}}return;}}')
        else: L.append(f'{{u32 q={R(s)};{D}DYN(c,q);return;}}')
        if (isbr(w) or o==3 or fn==9 and o==0) and a+8 not in f.seen: L.append(go(a+8))
        elif (isbr(w) or o==3 or fn==9 and o==0) and nx in f.lab: f.lab.add(a+8); L.append(go(a+8)); SLOTS.append(nx)      # the delay slot is also a place others jump to: it was done above, not again on the way on
    return [x for x in L if x]
# ---- the console's registers in local variables ----
# In c->r[] every single instruction reads and writes memory. So a function keeps them in variables: what it needs is read from c at the start and after a call, what it changed is written
# back before a call and at the end, but only registers that anybody may look at there (CALLS, RETS: found by going through all functions).
RX=re.compile(r'c->r\[(\d+)\]|c->(hi|lo)\b'); num=lambda m:int(m[1]) if m[1] else 32+(m[2]=='lo')
CX=re.compile(r'\b\w+\(c(?:,[^;]*)?\);')
class Ln: pass
def parse(L):
    out=[];lab={}
    for i,x in enumerate(L):
        n=Ln();n.x=x;n.ev=[];n.go=[];n.fall=True;out.append(n)
        m=re.match(r'L_(\w+):;$',x)
        if m: lab[m[1]]=i; continue
        pos=0;cond=False
        for st in re.findall(r'[^;]*;',x):
            if 'if(' in st or 'switch(' in st: cond=True
            m=re.search(r'goto L_(\w+);',st)
            ds=re.search(r'(?:^|[{}])(?:c->r\[(\d+)\]|c->(hi|lo))=(?!=)',st)
            us=[num(k) for k in RX.finditer(st) if not(ds and k.start()==ds.end()-1-len(k[0]))]
            if re.search(r'\bMULTU?\(|\bDIVU?\(',st): d=[32,33]
            else: d=[int(ds[1]) if ds[1] else 32+(ds[2]=='lo')] if ds else []
            n.ev.append(('u',us)); 
            if d: assert not cond,x; n.ev.append(('d',d))
            if CX.search(st): n.ev.append(('c',(cond,callee(st))))
            if m: n.ev.append(('g',m[1])); n.go.append(m[1]); n.fall=n.fall and cond
            if st.endswith('return;'): n.ev.append(('r',cond)); 
            if st.endswith('return;') and (not cond or 'default:' in x): n.fall=False
    return out,lab
M=lambda rs:sum(1<<r for r in set(rs))
ALL=(1<<34)-2; ABI=M([2,3,*range(16,24),28,29,30,31]); LIBIN=M([*range(2,12),*range(16,24),28,29,30,31])      # what the engine's own functions may look at
def sum_or(g):
    m=0
    for x in g: m|=x
    return m
ENTRY={};EXIT=collections.defaultdict(lambda:ABI);DYNX=[0]
def callee(st):
    m=re.search(r'\bDYN\(c,0x(\w+)u\)',st)
    if m: return 'DYN:'+m[1] if any(f'{I.tag}_{m[1]}' in ENTRY for I in allI) else 'DYN'          # a call into whatever overlay is loaded
    return re.search(r'\b(\w+)\(c[,)]',st)[1]
def these(n): return [x for x in (f'{I.tag}_{n[4:]}' for I in allI) if x in ENTRY]
def entry(n): return M([])|sum_or(ENTRY[x] for x in these(n)) if n.startswith('DYN:') else ALL if n=='DYN' or re.match(r'h_8[0-9a-f]{7}$',n) else LIBIN if n.startswith('h_') else ENTRY.get(n,0)
ARGS=M([4,5,6,7,*range(16,24),28,29,30,31])
def reads(n): return sum_or(ENTRY[x] for x in these(n)) if n.startswith('DYN:') else ARGS if n=='DYN' or n.startswith('h_') else ENTRY.get(n,0)      # by the rules of the compiler: enough to know what a function has to leave behind
def prep(out):                         # register sets as bits
    for n in out: n.ev=[(k,M(v)) if k in 'ud' else (k,v) for k,v in n.ev]
def flow(me,out,lab,dirty=None,rec=None):        # which registers are still needed, line by line, backwards. dirty: with what has to be written back
    N=len(out);live=me.live if dirty is None else [0]*(N+1);ex=EXIT[me.name]
    def line(i,note):
        n=out[i];s=live[i+1] if n.fall else 0;D=None
        if dirty is not None:
            D=[];t=dirty[i]
            for k,v in n.ev:
                D.append(t)
                if k=='d': t|=v
                elif k=='c' and not v[0]: t=0
        for q in range(len(n.ev)-1,-1,-1):
            k,v=n.ev[q]
            if k=='u': s|=v
            elif k=='d': s&=~v
            elif k=='g': s|=live[lab[v]]
            elif k=='r':
                w=ex if D is None else D[q]&ex
                s=w if not v else s|w
                if note is not None: note.append(('r',w,0))
            elif k=='c':
                tail=q+1<len(n.ev) and n.ev[q+1][0]=='r'
                a=ex if tail else s
                if D is None:
                    if note is not None: note.append((v[1],a,0))
                    s|=reads(v[1])|(a if tail else 0)
                else:
                    w=D[q]&(entry(v[1])|(ex if tail else sem_live(me,out,lab,i,q)))
                    note is not None and note.append(('c',w,0 if tail else s)); s|=w
        if note is not None: note.reverse()
        return s
    ch=True
    while ch:
        ch=False
        for i in range(N-1,-1,-1):
            if dirty is not None and dirty[i] is None: continue
            s=line(i,None)
            if s!=live[i]: live[i]=s;ch=True
    if rec is not None:
        for i in range(N): x=[]; (dirty is None or dirty[i] is not None) and line(i,x); rec.append(x)
    return live
def sem_live(me,out,lab,i,q):          # needed after event q of line i, whoever wrote it
    n=out[i];s=me.live[i+1] if n.fall else 0;ex=EXIT[me.name]
    for z in range(len(n.ev)-1,q,-1):
        k,v=n.ev[z]
        if k=='u': s|=v
        elif k=='d': s&=~v
        elif k=='g': s|=me.live[lab[v]]
        elif k=='r': s=ex if not v else s|ex
        elif k=='c': s|=reads(v[1])|ex
    return s
def analyse():                         # over all functions, until nothing changes
    fs=[]
    for tag,e in bodies: ENTRY[f'{tag}_{e:08x}']=0
    for (tag,e),(L,dc) in bodies.items():
        f=Ln();f.name=f'{tag}_{e:08x}';f.out,f.lab=parse(L);prep(f.out);f.live=[0]*(len(f.out)+1);fs.append(f);bodies[tag,e]=(f,dc);ENTRY[f.name]=0
    by=collections.defaultdict(set)
    for f in fs:
        for n in f.out:
            for k,v in n.ev:
                if k=='c':
                    for z in (these(v[1]) if v[1].startswith('DYN:') else [v[1]]): by[z].add(f.name)
    byn={f.name:f for f in fs};todo=set(byn);rounds=0
    while todo:
        rounds+=1;nx=set()
        for f in [f for f in fs if f.name in todo]:
            rec=[];live=flow(f,f.out,f.lab,None,rec)
            if live[0]!=ENTRY[f.name]: ENTRY[f.name]=live[0]; nx|=by[f.name]
            for x in rec:
                for k,a,_ in x:
                    if k=='r' : continue
                    if k=='DYN' or k.startswith('h_'):
                        if k=='DYN' and a&~DYNX[0]: DYNX[0]|=a; print('DYN',f.name,'%x'%(a&~ABI)); nx|=set(byn)
                    for z in (these(k) if k.startswith('DYN:') else [k]):
                        if z in byn and a&~EXIT[z]: EXIT[z]|=a; nx.add(z)
        for k in byn: EXIT[k]|=DYNX[0]
        todo=nx
    print('registers: rounds',rounds,'needed after unknown calls %x'%DYNX[0])
def localize(f):
    out,lab=f.out,f.lab;N=len(out);d=[None]*(N+1);d[0]=0;wk=[0]
    def push(j,s):
        if d[j] is None: d[j]=s;wk.append(j)
        elif s&~d[j]: d[j]|=s;wk.append(j)
    while wk:
        i=wk.pop()
        if i>=N: continue
        n=out[i];s=d[i]
        for k,v in n.ev:
            if k=='d': s|=v
            elif k=='c' and not v[0]: s=0
            elif k=='g': push(lab[v],s)
        if n.fall: push(i+1,s)
    recs=[];live=flow(f,out,lab,d,recs); B=lambda m:[r for r in range(34) if m>>r&1]
    nm=lambda r:('r%d'%r if r<32 else 'hi' if r==32 else 'lo'); mem=lambda r:('c->r[%d]'%r if r<32 else 'c->hi' if r==32 else 'c->lo')
    used=set();res=[]
    for i,n in enumerate(out):
        if d[i] is None: continue
        rec=[(a,B(b),B(z)) for a,b,z in recs[i]];y=[];k=0
        x=RX.sub(lambda m:nm(num(m)),n.x)
        x=re.sub(r'\b(MULTU?|DIVU?)\(',r'\1_(',x)
        pend=False
        for st in re.findall(r'[^;]*;|[^;]+$',x):
            m=CX.search(st)
            if m:
                kind,q,af=rec[k];k+=1;assert kind=='c',n.x
                # nothing has to be read again when the function ends right here
                nxt=x[x.index(st)+len(st):]
                if nxt.startswith('return;'): af=()
                st=st[:m.start()]+''.join(f'{mem(z)}={nm(z)};' for z in sorted(q))+st[m.start():]+''.join(f'{nm(z)}={mem(z)};' for z in sorted(af)); used|=set(q)|set(af)
            elif st.endswith('return;'):
                kind,q,af=rec[k];k+=1;assert kind=='r',n.x
                st=st[:-7]+''.join(f'{mem(z)}={nm(z)};' for z in sorted(q))+'return;'; used|=set(q)
            y.append(st)
        res.append(''.join(y)); used|={num(m) for m in RX.finditer(n.x)}
        if re.search(r'\b(MULT|DIV)',n.x): used|={32,33}
    ent=B(live[0])
    head=''.join(f'u32 {nm(z)}'+(f'={mem(z)}' if z in ent else '')+';' for z in sorted(used))
    return ([head] if head else [])+res
def wrap(I,e,L):
    t=f'void {I.tag}_{e:08x}(C*c){{ /* {names.get(e,"") if I is exe else ""} */\n'+'\n'.join(L)+'\n}'
    if I is exe and e in MASKED: t='#pragma push_macro("P")\n#undef P\n#define P(a) PM(a)\n'+t+'\n#pragma pop_macro("P")'
    return branches(f'{I.tag}_{e:08x}',t)
# Which way the branches go in a race (games/GAME/branch.txt, counted by a PC program made with BRCOUNT=1): the compiler puts what is hardly ever run behind the rest of its function,
# so that the busy parts lie close together in the code cache. It changes no result
BR={}; brN=[]
if os.path.exists(game+'/branch.txt'): BR=dict(l.split() for l in open(game+'/branch.txt'))
def branches(f,t):
    n=[0]
    def one(m):
        k=f'{f}#{n[0]}'; n[0]+=1
        if os.environ.get('BRCOUNT'): brN.append(k); return f'if(BC({len(brN)-1},{m[1]})){{goto '
        w=BR.get(k); return f'if({w}({m[1]})){{goto ' if w else m[0]
    return re.sub(r'\bif\((.+?)\)\{goto ',one,t)
os.makedirs(out,exist_ok=True)
def write(p,t):
    if not os.path.exists(p) or open(p).read()!=t: open(p,'w').write(t)
bodies={}
for I in allI:
    for e in sorted(e for e in I.F if I.F[e]): dc=set(); L=gen(I,e,dc); bodies[I.tag,e]=(L,dc)
if not os.environ.get('NOLOCAL'): analyse()
def body(I,e,decl):
    L,dc=bodies[I.tag,e]; decl|=dc; return wrap(I,e,L if os.environ.get('NOLOCAL') else localize(L))
for I in allI:
    good=sorted(e for e in I.F if I.F[e]);tab=sorted(good+([a for a in hl] if I is exe else []))
    parts=16 if I is exe else 1
    for k in range(parts):
        mine=good[len(good)*k//parts:len(good)*(k+1)//parts];decl=set();bod=[body(I,e,decl) for e in mine]
        decl|={f'{I.tag}_{e:08x}' for e in mine}
        if k==0: decl|={fname(I,e) for e in tab}
        t='#include "rec.h"\n'+'\n'.join(f'void {d}(C*);' for d in sorted(decl))+'\n'+'\n'.join(bod)+'\n'
        if k==0: t+=f'const FnEnt t_{I.tag}[]={{'+''.join(f'{{0x{e:x}u,{fname(I,e)}}},\n' for e in tab)+f'}};const int n_{I.tag}={len(tab)};\n'
        write(f'{out}/{I.tag}{k if parts>1 else ""}.c',t)
    n=len(set().union(*[I.F[e].seen for e in good])) if good else 0
    print(I.tag,'functions',len(good),'instructions',n,'unknown jumps',[hex(x) for x in sorted(set(I.dyn))],'rejected',[hex(e) for e in I.F if not I.F[e] and not(I is exe and e in hl)])
write(out+'/code.txt',''.join(f'{I.tag} {a:x}\n' for I in allI for a in sorted(set().union(*[f.seen for f in I.F.values() if f]))))
print('loads whose old value is read:',sorted(set(loads)))
if os.environ.get('BRCOUNT'): write(out+'/bc.c','typedef struct F F; F *fopen(const char *,const char *); int fprintf(F *,const char *,...); int fclose(F *); char *getenv(const char *);\nunsigned g_bc[%d][2]; static const char *const nm[]={%s};\nvoid bcOut(void){ int i; F *f; if(!getenv("BRC"))return; f=fopen(getenv("BRC"),"w"); for(i=0;i<%d;i++) if(g_bc[i][0]|g_bc[i][1]) fprintf(f,"%%s %%u %%u\\n",nm[i],g_bc[i][0],g_bc[i][1]); fclose(f); }\n'%(len(brN),','.join('"%s"'%k for k in brN),len(brN)))
write(out+'/ovl.c','#include "rec.h"\n'+''.join(f'extern const FnEnt t_{I.tag}[];extern const int n_{I.tag};' for I in allI)+'\nconst OvlEnt g_ovl[]={'+','.join(f'{{"{I.tag[1:]}",0x{I.base:x}u,t_{I.tag},&n_{I.tag}}}' for I in allI)+f'}};const int g_novl={len(allI)};\n'
 +'const LbaEnt g_lba[]={'+''.join('{%d,%d},'%(l,i+1) for i,o in enumerate(G.get('overlays',[])) for l in o['lba'])+'{-1,0}};\n')
# the same for the translator on the phone (engine/src/jit.c): the engine's functions by address, and the game's own ones that game.c calls
hk=[(a,'h_'+n,0) for a,n in hl.items()]+[(a,f'h_{a:08x}',0) for a in own]+[(a,'h_'+n,int([i for i,o in enumerate(G['overlays']) if 'o'+o['name']==t][0])+1 if t!='f' else 0) for (t,a),n in special.items()]
hk=sorted(set(hk)); raw_=sorted(set(re.findall(r'\bf_(8[0-9a-f]{7})\b',code)))
os.makedirs(out+'/jit',exist_ok=True)
write(out+'/jit/jit_tab.c','#include "rec.h"\n#include "jit.h"\n'+''.join(f'void {f}(C*);' for f in sorted({h[1] for h in hk}))+'\nconst HookEnt g_hook[]={'+',\n'.join('{0x%xu,%s,%d}'%h for h in hk)+'};const int g_nhook=%d;\n'%len(hk)
 +''.join(f'void f_{a}(C*c){{jit_call(c,0x{int(a,16)|1:x}u);}}\n' for a in raw_)
 +'const OvlEnt g_ovl[]={'+','.join(f'{{"{I.tag[1:]}",0x{I.base:x}u,0,0}}' for I in allI)+f'}};const int g_novl={len(allI)};\n'
 +'const LbaEnt g_lba[]={'+''.join('{%d,%d},'%(l,i+1) for i,o in enumerate(G.get('overlays',[])) for l in o['lba'])+'{-1,0}};\n')
# geometry commands: every form of MVMVA can be made from its number; the others must be in gte.c
known=set(re.findall(r'GF\((0x[0-9a-f]+)\)',open(src+'/gteops.h').read())); used=set()
for f in glob.glob(out+'/*.c'): used|=set(re.findall(r'GTE_CMD\((0x[0-9a-f]+)\)',open(f).read()))
extra=sorted(used-known); mv=[x for x in extra if int(x,16)&63==0x12]; odd=[x for x in mv if int(x,16)>>17&3==3 or int(x,16)>>13&3==2]; miss=[x for x in extra if x not in mv]
write(out+'/gteextra.h','#define GTE_EXTRA(X) '+' '.join('X(%s)'%x for x in mv)+'\n')
if odd: print('MVMVA with the matrix 3 or the far colour, which the chip does in a way of its own:',odd)
if miss: print('GEOMETRY COMMANDS NOT IN gte.c:',miss)
# the size of the picture memory, which SetDrawEnv's helpers read first of all: GEnv + 4
genv=0
if 'SetDrawEnv' in at:
    for a in range(at['SetDrawEnv'],at['SetDrawEnv']+0x800,4):
        w,v=exe.rd(a),exe.rd(a+4)
        if w>>26==15 and v>>26==33 and (v>>21&31)==(w>>16&31): genv=((w&0xffff)<<16)+s16(v)-4; break
raw=''.join(open(f).read() for f in srcs+[game+'/game.h'])
need=sorted(set(re.findall(r'\bLIB_(\w+)',raw))-{'ENTRY','ID','EXELBA','HWFROM','HWTO','STACK','GEnv','name'})
print('loops that wait:',' '.join('%08x'%x for x in sorted(set(WAITS))))
print('delay slots that are jumped to:',' '.join('%08x'%x for x in sorted(set(SLOTS))))
print('not in this game:',[n for n in need if n not in at])
write(out+'/lib.h','/* made by tools/rec.py */\n#define LIB_ID "%s"\n#define LIB_ENTRY 0x%xu\n#define LIB_EXELBA %d\n#define LIB_STACK 0x%xu\n#define LIB_HWFROM 0x%xu\n#define LIB_HWTO 0x%xu\n#define LIB_GEnv 0x%xu\n'%(G['id'],E.pc,G.get('exelba',24),X('stack',0x801fff00),X('hwfrom',exe.textend),X('hwto',exe.end),genv)
 +''.join('#define LIB_%s 0x%xu\n'%(n,at.get(n,0)) for n in need))
