#!/bin/bash
# J=1: with the translator (engine/src/jit.c) instead of the code translated here: armj.elf
# arm.sh GAME: the phone's code (ARM11): build/GAME/all.o for the .sisx, and build/GAME/arm.elf, the same linked with engine/pc/stub.c, to see that nothing is missing
G=$1; cd "$(dirname "$(readlink -f "$0")")/.."; [ -f build/$G/gen/lib.h ] || { echo "first: tools/mk.sh $G"; exit 1; }; . ~/symbian/env.sh
export N=$(ls -d ~/Android/Sdk/ndk/28*/toolchains/llvm/prebuilt/linux-x86_64/bin | tail -1) GAMEDIR=${GAMEDIR_:-games/$G} B=build/$G; J=${J:+j}; export AO=$B/arm$J; [ -n "$J" ] && DEF="${DEF--DMASKALL} -DJIT $JT"; mkdir -p $AO
DEF=${DEF--DMASKALL}; export F="--target=armv6-none-eabi -mcpu=arm1136jf-s -marm -mfloat-abi=soft -mno-unaligned-access -ffreestanding -fsigned-char -fno-strict-aliasing -fwrapv -fomit-frame-pointer -fno-vectorize -fno-slp-vectorize -fno-unwind-tables -fno-asynchronous-unwind-tables -fno-addrsig -fno-ident -std=gnu99 -DPHONE -DPHONEMEM $DEF -w -O2 -I$GAMEDIR -I$B/gen -Iengine/src -fno-builtin"
one() { o=$AO/$(basename $1 .c).o; [ -f $o ] && [ -z "$(find $1 $(case $1 in build/*/gen/*) echo engine/src/rec.h engine/src/gte.h engine/src/gteops.h;; *) echo engine/src/*.h engine/src/cd.c engine/src/disc.c engine/any/*.c engine/src/ds.c $GAMEDIR/*.[ch] $B/gen/lib.h;; esac) tools/arm.sh -newer $o 2>/dev/null)" ] && return; case $1 in engine/src/gte.c) X="-nostdinc -Iengine/src/shim -ffunction-sections";; engine/*) X="-nostdinc -Iengine/src/shim";; *) X=-ffunction-sections;; esac
	rm -f $o; touch $o.s; if $N/clang $F $X -c $1 -o $o.t && $N/llvm-objcopy -R .ARM.exidx -R .rel.ARM.exidx -R .ARM.attributes -R .note.GNU-stack -R .comment $o.t $o.u && python3 -I tools/armfix.py $o.u; then touch -r $o.s $o.u; mv $o.u $o; fi; rm -f $o.s $o.t $o.u; }; export -f one
S="$(ls $B/gen/${J:+jit/}*.c) ${J:+engine/src/jit.c} $(for x in ${GAMEDIR_:+psyq} rt gpu gte spu film state popup rumble cdz div mem show; do [ -f engine/src/$x.c ] && echo engine/src/$x.c; done) engine/pc/stub.c"
echo "$S" | tr ' ' '\n' | xargs -P $(nproc) -I{} bash -c 'one {}' 2>&1 | grep -E 'error|rror:' | head -20
O=; for f in $S; do o=$AO/$(basename $f .c).o; [ -f $o ] || { echo "error: $f was not compiled"; exit 1; }; [ $f = engine/pc/stub.c ] || O="$O $o"; done
[ -f games/$G/hot.txt ] && H=games/$G/hot.txt || H=/dev/null
python3 -I - $H games/$G/order.txt $AO > $B/all$J.ld <<'P'
import sys,os
o=[l.split() for l in open(sys.argv[2])] if os.path.exists(sys.argv[2]) else []       # the order tools/layout.c found: fewest misses in the code cache
t=open('engine/src/all.ld').read().replace('@HOT@','\n'.join(' *(.text.%s)'%l.strip() for l in open(sys.argv[1])))
print(t.replace(' *(SORT(.text.h.*))','\n'.join(' . = ALIGN(32); %s/%s(%s)'%(sys.argv[3],f,n) for f,n in o)+'\n . = ALIGN(32); *(SORT(.text.h.*))'))
P
rm -f $AO/id.o; echo "const unsigned g_buildId = 0x$(cat $O | md5sum | head -c 8);" > $AO/id.c; one $AO/id.c
arm-none-symbianelf-ld -r -Map $B/all$J.map -T $B/all$J.ld -o $B/all$J.o $O $AO/id.o 2>&1 | grep -v 'size of symbol'; python3 -I tools/secalign.py $B/all$J.o
rm -f $B/arm$J.elf; arm-none-symbianelf-ld -Ttext 0x10010000 -e t_main --no-undefined -o $B/arm$J.elf $B/all$J.o $AO/stub.o $(arm-none-symbianelf-gcc -print-libgcc-file-name) 2>&1 | grep -v 'size of symbol' | head -${LN:-20}; [ -f $B/arm$J.elf ] && echo "$G ok: $(arm-none-symbianelf-size $B/arm$J.elf | tail -1)"
