"""ramdiff.py A B: folders with ramNNNNN (DUMPS="first step" tools/arn.sh): the first ones that differ, and where"""
import sys,os
A,B=sys.argv[1:3]
for f in sorted(x for x in os.listdir(A) if x[:3]=='ram' and os.path.exists(B+'/'+x)):
    a,b=open(A+'/'+f,'rb').read(),open(B+'/'+f,'rb').read(); d=[i for i in range(0,len(a),4) if a[i:i+4]!=b[i:i+4]]
    print(f,len(d),' '.join('%x:%s/%s'%(0x80000000+i,a[i:i+4][::-1].hex(),b[i:i+4][::-1].hex()) for i in d[:10]))
