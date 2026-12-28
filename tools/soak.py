"""soak.py SEED END [fight [CHOICE]]: a script of random keys, as a person who tries everything. fight: the menu entry CHOICE places down (0 arcade), a random fighter, then fighting without end, through wins, losses and continue"""
import sys,random
s,end=int(sys.argv[1]),int(sys.argv[2]); r=random.Random(s); t=400; o=['%d START 6'%t]; t=520
if len(sys.argv)>3:
    c=int(sys.argv[4]) if len(sys.argv)>4 else 0; o=['560 START 5']; t=800
    for i in range(c): o.append('%d DOWN 5'%t); t+=20
    o.append('%d X 5'%t); t+=200
    for i in range(r.randrange(8)): o.append('%d %s 5'%(t,r.choice(['LEFT','RIGHT','DOWN']))); t+=20
    while t<end:
        k=r.random(); d=r.choice(['','LEFT+','RIGHT+','DOWN+','UP+']); n=r.randrange(4,12)
        if k<.72: o.append('%d %s%s %d'%(t,d,r.choice(['SQR','X','SQR','X','CIR','R1']),n))
        elif k<.96: o.append('%d %s %d'%(t,r.choice(['LEFT','RIGHT','DOWN','UP','TRI','L1','L2','R2']),n*3)); t+=n*2
        elif k<.97: o.append('%d START 5'%t); o.append('%d START 5'%(t+50)); t+=60
        t+=n+r.randrange(3,14)
else:
    while t<end:
        k=r.choices(['X','DOWN','UP','LEFT','RIGHT','TRI','START','SQR','CIR'],[34,14,10,12,18,3,4,2,1])[0]; o.append('%d %s 5'%(t,k)); t+=r.choice([25,35,50,80])
o+=['600 shots %d %d'%((end-620)//39,39),'%d end'%end]; print('\n'.join(sorted(o,key=lambda l:int(l.split()[0]))))
