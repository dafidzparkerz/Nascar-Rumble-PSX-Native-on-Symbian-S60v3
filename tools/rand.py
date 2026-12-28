"""rand.py SEED END: a script of random keys for tools/run.sh; a menu is left with X or Start"""
import sys,random
r=random.Random(int(sys.argv[1])); e=int(sys.argv[2]); t=650; m=int(sys.argv[1])%6
print(t,'START 5'); t+=200
for i in range(m%5): print(t,'RIGHT 5'); t+=40
if m==5: print(t,'DOWN 5'); print(t+40,'DOWN 5'); t+=80
print(t,'START 5'); t+=100
while t<e-50:
    k=r.choice(['X','X','SQR','CIR','TRI','LEFT','RIGHT','RIGHT','UP','DOWN','SQR+RIGHT','X+DOWN','CIR+LEFT','START' if r.random()<.15 else 'X','L1','R1']); n=r.choice([3,4,4,6,20,40]); print(t,k,n); t+=n+r.choice([2,5,15,30])
print(e-1200,'shots 200 6'); print(e,'end')
