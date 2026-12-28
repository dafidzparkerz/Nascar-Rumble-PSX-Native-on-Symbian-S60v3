#!/usr/bin/env python3
"""words.py BASE FROM TO DUMP...: the words that are not 0 in dumps of the console's memory (DUMPS="first step" tools/anyrun.sh ...): BASE hexadecimal, offsets from it"""
import sys, struct
g, a, z = (int(x, 16) for x in sys.argv[1:4])
for f in sys.argv[4:]:
    b = open(f, 'rb').read(); print(f[-5:], ' '.join('%x:%x' % (o, w) for o in range(a, z, 4) for w in struct.unpack_from('<I', b, (g + o) & 0x1fffff) if w))
