"""live.py GAME [DUMP...]: instructions the program writes to. From the decompiled text (../ghidra/out) every store to a fixed address that is an instruction, and from memory dumps every instruction that no longer is as on the disc. Those not in "live"/"livebranch" of game.json are missing"""
import sys,json,re,glob,os,struct
g=json.load(open('games/%s/game.json'%sys.argv[1])); known={int(a,16) for a in g.get('live',[])+g.get('livebranch',[])}; code={}
DATA={0x80034674,0x80034678,0x80015274,0x80015278,0x8001527c,0x80015280,0x80015284,0x8001908c}      # numbers between the functions, never run
known|=DATA
for l in open('build/%s/gen/code.txt'%sys.argv[1]): t,a=l.split(); code.setdefault(t,set()).add(int(a,16))
F='build/%s/files/'%sys.argv[1]; exe=open(F+g['exe'],'rb').read(); ovl=g['overlays']; n=0
print({t:len(c) for t,c in code.items()})
for f in glob.glob('../ghidra/out/*.c'):
    t='o'+os.path.basename(f)[:-2]
    for m in re.finditer(r'(?:Ram|_)(80[01][0-9a-f]{5})\b[^;=\n(]*(?:\)\s*)?= ',open(f).read()):
        a=int(m[1],16); own=a in code['f'] or a in code.get(t,())
        if own and a not in known: n+=1; print('store',os.path.basename(f),hex(a),m[0][:60])
for d in sys.argv[2:]:
    b=open(d,'rb').read(); wd=lambda a:struct.unpack('<I',b[a&0x1fffff:][:4])[0]; ld=struct.unpack('<I',exe[0x18:0x1c])[0]
    L=[a for a in code['f'] if exe[2048+a-ld:][:4]!=b[a&0x1fffff:][:4]]; x=[hex(a) for a in L if a not in known]; print(d,'program: changed',len(L),'unknown',x)
    best=None
    for o in (ovl if isinstance(ovl,list) else ovl.items()):
        tag=o['name'] if isinstance(o,dict) else o[0]; base=int(o['base'],16) if isinstance(o,dict) else int(o[1]['base'],16); fn=o.get('file',tag+'.OVR') if isinstance(o,dict) else o[1].get('file',tag+'.OVR')
        v=open(F+fn,'rb').read(); c=code.get('o'+tag,()); L=[a for a in c if v[a-base:][:4]!=b[a&0x1fffff:][:4]]
        if best is None or len(L)/max(1,len(c))<best[0]: best=(len(L)/max(1,len(c)),tag,len(L),[hex(a) for a in sorted(L)[:20]])
    print(d,'overlay',best[1:])
