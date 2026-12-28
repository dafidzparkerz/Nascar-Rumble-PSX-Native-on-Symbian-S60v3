#!/bin/bash
# dec.sh ADDRESS|NAME...: decompiled functions of the program (../ghidra/run.sh MAIN)
cd "$(dirname "$(readlink -f "$0")")/.."; python3 -I ../ghidra/scripts/fn.py ../ghidra/out/MAIN.c "$@" | cut -c1-${W:-200}
