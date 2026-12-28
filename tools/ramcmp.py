"""ramcmp.py A B: where two dumps of the console's memory differ, in pieces"""
import sys
a,b=[open(f,'rb').read() for f in sys.argv[1:3]]; r=[]
for i in range(0,len(a),4):
    if a[i:i+4]!=b[i:i+4]:
        if r and i-r[-1][1]<=256: r[-1][1]=i; r[-1][2]+=1
        else: r.append([i,i,1])
print(len(r),'pieces'); print(' '.join('%x-%x(%d)'%(0x80000000+x,0x80000000+y,n) for x,y,n in r[:60]))
