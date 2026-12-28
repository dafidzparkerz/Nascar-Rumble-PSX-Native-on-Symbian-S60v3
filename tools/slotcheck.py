"""slotcheck.py EXE LISTFILES...: delay slots that are also jumped to, in the translated code (the label right after a branch or call that falls through), from the C made by rec.py"""
import sys,re,glob
for d in sys.argv[1:]:
    calls=br=0; ex=[]
    for f in glob.glob(d+'/f*.c')+glob.glob(d+'/*/f*.c'):
        L=open(f).read().split('\n')
        for i in range(len(L)-1):
            m=re.match(r'L_(\w{8}):;$',L[i+1])
            if not m: continue
            x=int(m[1],16)
            k=re.search(r'r31=0x(\w+)u;|c->r\[31\]=0x(\w+)u;',L[i])
            if k and int(k[1] or k[2],16)==x+4 and not re.search(r'(goto L_\w+;|return;)\s*$',L[i]): calls+=1; ex.append('%08x'%x)
    print(d,'calls',calls,ex[:30])
