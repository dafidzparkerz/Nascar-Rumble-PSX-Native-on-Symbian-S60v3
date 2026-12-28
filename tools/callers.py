"""callers.py NAME|ADDRESS...: who calls it in the program (translated code of tools/mk.sh)"""
import sys,re,glob
N={}
for l in open('build/syms.txt'):
    w=l.split()
    if w[2]=='F':
        for x in w[3].split('|'): N.setdefault(x,w[0])
cur=None;by={}
for f in sorted(glob.glob('build/rumble/gen/f*.c')):
    for l in open(f):
        m=re.match(r'void f_(\w+)\(C\*c\)\{',l)
        if m: cur=m[1]; continue
        for x in re.findall(r'\b[fh]_(\w+)\(c\)',l): by.setdefault(x,{}).setdefault(cur,0); by[x][cur]+=1
        for x in re.findall(r'DYN\(c,0x(\w+)u\)',l): by.setdefault(x,{}).setdefault(cur,0); by[x][cur]+=1
R={v:k for k,v in N.items()}
for n in sys.argv[1:]:
    a=N.get(n,n); r={**by.get(n,{}),**by.get(a,{}),**by.get(R.get(a,''),{})}; print(n,a,' '.join('%s%s'%(R.get(k,k),'x%d'%v if v>1 else '') for k,v in sorted(r.items(),key=lambda x:x[0] or '')))
