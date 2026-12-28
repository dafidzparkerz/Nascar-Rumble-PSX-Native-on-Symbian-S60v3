#!/bin/bash
# arv.sh NAME [BLANK PICTURES]: tools/arn.sh with a folder of its own, so that several can run at once, with the settings in the environment (W, H, PLAIN); uses the script the last arn.sh made
cd "$(dirname "$(readlink -f "$0")")/.."; O=build/run/arv_$1; mkdir -p $O; cp ${SCR:-build/rumble/arn/script} $O/script; [ -f $O/arm.elf ] && [ -z "$NEW" ] || cp build/rumble/arm.elf $O/arm.elf
FROMVB=${2:-3700} NPIC=${3:-60} timeout ${LIM:-400} build/arun $O/arm.elf build/rumble/disc $O/script $O > $O/stdout 2>&1; echo "== $1: $(grep -A${TOP:-8} 'pictures:\|STOP' $O/stdout | cut -c1-150)"
