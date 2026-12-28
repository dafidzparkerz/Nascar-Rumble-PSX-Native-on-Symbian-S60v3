#!/bin/bash
# run.sh NAME [SCRIPT]: the PC program with games/rumble/test/SCRIPT (or NAME).txt; pictures in build/run/NAME, all of them in build/run/NAME.png (COLS wide), what it said in build/run/NAME.out
cd "$(dirname "$(readlink -f "$0")")/.."; n=$1; s=games/rumble/test/${2:-$1}.txt; o=build/run/$n; mkdir -p $o; rm -f $o/*.ppm $o/ram*; [ -n "$SAVES" ] && d=$SAVES || d=build/rumble/disc
[ -n "$PRIV" ] && { d=$o/disc; mkdir -p $d/card $d/states; ln -sf "$(readlink -f build/rumble/disc/track1.bin)" $d/track1.bin; [ "$PRIV" = copy ] && cp build/rumble/disc/card/* $d/card/ 2>/dev/null; }
P=; [ "$(sh -c "echo \$\$")" -gt 60000 ] && P="unshare -Upf --map-root-user"      # a 32-bit program cannot run with a process number above 65535: it gets numbers of its own
timeout ${LIM:-55} $P build/rumble/run $d $s $o > $o.out 2>&1; e=$?
python3 - $o ${COLS:-5} <<'P'
import sys,glob; from PIL import Image,ImageDraw
f=sorted(glob.glob(sys.argv[1]+'/s*.ppm')); c=int(sys.argv[2]); n=len(f)
if n:
    s=Image.new('RGB',(c*324,(n+c-1)//c*244)); d=ImageDraw.Draw(s)
    for i,x in enumerate(f): p=(i%c*324,i//c*244); s.paste(Image.open(x),p); d.text((p[0]+3,p[1]+3),x[-9:-4],fill=(0,255,0))
    s.save(sys.argv[1]+'.png')
P
echo "== $n: status $e, $(ls $o/*.ppm 2>/dev/null | wc -l) pictures; $(tail -1 $o.out | cut -c1-160)"
