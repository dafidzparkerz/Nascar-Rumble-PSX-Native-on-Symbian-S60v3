#!/bin/bash
# mask.sh SCRIPT MASK...: every second step undrawn, with FULL=MASK (games/rumble/game.c); compares memory above 801b0000 with FULL=15
cd "$(dirname "$(readlink -f "$0")")/.."; s=$1; shift
one() { HOLLOW=1 FULL=$2 DUMP=build/run/m$1_$2.ram PRIV=1 bash tools/run.sh m$1_$2 $1 >/dev/null; }; export -f one
printf '%s\n' 15 $* | xargs -P 4 -I{} bash -c "one $s {}"
for m in $*; do echo "== $m: $(python3 tools/ramcmp.py build/run/m${s}_$m.ram build/run/m${s}_15.ram | tail -1 | tr ' ' '\n' | grep -E '^(8000|801[b-f])' | tr '\n' ' ' | cut -c1-600)"; done
