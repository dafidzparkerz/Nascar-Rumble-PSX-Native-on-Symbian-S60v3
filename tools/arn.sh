#!/bin/bash
# J=j: with the translator
# arn.sh GAME SCRIPT [BLANK PICTURES]: the phone's ARM11 code (tools/arm.sh) in an emulator, pictures in build/GAME/arn; from BLANK on it estimates the time of so many pictures
cd "$(dirname "$(readlink -f "$0")")/.."; G=$1; O=build/$G/arn$J; mkdir -p $O; rm -f $O/*.ppm; D=~/tools/recomp-venv/lib/python3.10/site-packages/unicorn; [ build/arun -nt engine/pc/run.c ] || gcc -O2 -w -I$D/include engine/pc/run.c -o build/arun $D/lib/libunicorn.so.2 -Wl,-rpath,$D/lib
python3 -I - $2 > $O/script <<'P'
import sys
K={n:1<<i for i,n in enumerate('SELECT L3 R3 START UP RIGHT DOWN LEFT L2 R2 L1 R1 TRI CIR X SQR STATE MAC1 MAC2 MAC3'.split())};ev=[]
for l in open(sys.argv[1]):
    w=l.split()
    if not w or w[0][0]=='#':continue
    t=int(w[0])
    if w[1]=='shot':ev.append((t,1,'shot s%05d'%t))
    elif w[1]=='shots':ev+=[(t+k*int(w[2]),1,'shot s%05d'%(t+k*int(w[2]))) for k in range(int(w[3]))]
    elif w[1]=='end':ev.append((t,2,'end'))
    else:b=sum(K[k] for k in w[1].split('+'));ev+=[(t,0,'%x'%b),(t+(int(w[2]) if len(w)>2 else 4),0,'0')]
end=min(e[0] for e in ev if e[1]==2)
for e in sorted(ev,key=lambda e:e[:2]):
    if e[0]<=end:print(e[0],e[2])
P
FROMVB=${3:-0} NPIC=${4:-0} timeout ${LIM:-50} build/arun build/$G/arm$J.elf build/$G/disc $O/script $O > $O/stdout 2>&1; echo "== $G: status $?; pictures $(ls $O/*.ppm 2>/dev/null | wc -l)"; grep -A${TOP:-6} 'pictures:\|STOP' $O/stdout || tail -3 $O/stdout | cut -c1-200
