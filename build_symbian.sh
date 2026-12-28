#!/bin/bash
# build_symbian.sh [e6]: dist/NascarRumble_S60v3.sisx, or with e6 dist/NascarRumble_E6_640x480.sisx (Symbian^3, full screen, touch launcher) = the program alone. The game reads the user's own disc (.cdz or .bin) from the folder Data\rumble of the memory card.
# Machine paths can be put in ./local.env: SYMBIAN_ENV (script that sets EPOCROOT and PATH), SIGNKEY (.cer/.key without extension)
set -e; cd "$(dirname "$0")"; R=$(pwd); [ -f local.env ] && . ./local.env; . "${SYMBIAN_ENV:-$HOME/symbian/env.sh}"; E=${EPOCROOT%/}/epoc32; mkdir -p build dist symbian/sis
OUT=NascarRumble_S60v3; MAP=rumble; IDS=; if [ "$1" = e6 ]; then OUT=NascarRumble_E6_640x480; MAP=rumble_e6; IDS=$'\n[0x1028315F], 0, 0, 0, {"S60ProductID"}\n[0x20022E6D], 0, 0, 0, {"Symbian^3ProductID"}'; M=symbian/group/rumble.mmp; cp $M build/mmp.keep; trap "cp $R/build/mmp.keep $R/symbian/group/rumble.mmp" EXIT; echo 'MACRO           E6' >> $M; fi
[ -f build/rumble/gen/lib.h ] || bash tools/mk.sh rumble; bash tools/arm.sh rumble > build/arm.log || { tail build/arm.log; exit 1; }; grep -iE "undefined|rror" build/arm.log | head;  V=$(sed -n 's/^#define VERSION "\([0-9]*\)\.\([0-9]*\)".*/\1,\2,0/p' symbian/src/main.cpp)
mkdir -p $E/release/armv5/urel;
rm -f $E/release/armv5/urel/rumblecore.lib; arm-none-symbianelf-ar rcs $E/release/armv5/urel/rumblecore.lib build/rumble/all.o
rm -f $E/release/gcce/urel/rumble.exe; (cd symbian/group; bldmake bldfiles; abld clean gcce urel; abld build gcce urel) > build/symbian.log 2>&1 || true
grep -iE "error|undefined ref|multiple def" build/symbian.log | head -40 || true; [ -f $E/release/gcce/urel/rumble.exe ] || { tail -30 build/symbian.log; exit 1; }
cp $E/release/gcce/urel/rumble.exe.map dist/$MAP.map
cat > symbian/sis/rumble.pkg <<P
&EN
#{"NASCAR Rumble"},(0xE0A7B01B),$V
%{"Port"}
:"Port"
[0x101F7961], 0, 0, 0, {"S60ProductID"}$IDS
"$E/release/gcce/urel/rumble.exe" - "!:\\sys\\bin\\rumble.exe"
"$E/data/z/resource/apps/rumble.rsc" - "!:\\resource\\apps\\rumble.rsc"
"$E/data/z/resource/apps/rumble_aif.mbm" - "!:\\resource\\apps\\rumble_aif.mbm"
"$E/data/z/private/10003a3f/apps/rumble_reg.rsc" - "!:\\private\\10003a3f\\import\\apps\\rumble_reg.rsc"
"$R/symbian/data/ui0.bin" - "!:\\data\\rumble\\ui0.bin"
"$R/symbian/data/ui1.bin" - "!:\\data\\rumble\\ui1.bin"
P
cd symbian/sis; K=${SIGNKEY:?put SIGNKEY=<path of the .cer/.key without extension> in local.env}; makesis rumble.pkg rumble_u.sis; signsis rumble_u.sis $R/dist/$OUT.sisx $K.cer $K.key; rm -f rumble_u.sis; ls -l $R/dist/*.sisx
