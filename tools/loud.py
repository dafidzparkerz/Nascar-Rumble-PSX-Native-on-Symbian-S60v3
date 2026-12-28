# loud.py FILE...: loudness of every second of a sound file made with SND=
import array,math,sys
for f in sys.argv[1:]:
    a=array.array('h',open(f,'rb').read()); n=44100; print(f,[int(math.sqrt(sum(x*x for x in a[i:i+n:7])*7/n)) for i in range(0,len(a)-n,n)])
