"""Reader for Sony's PsyQ .LIB archives and the OBJ files in them: code, symbols and relocations."""
import struct
HI, LO, JAL, WORD, GP = 82, 84, 74, 16, 100
class Obj:
    """secs: number -> [name, bytearray]; rel: (section, offset, type, symbol or None, section or None, addend); defs: name -> (section, offset)"""
    def __init__(s, lib, name): s.lib, s.name, s.secs, s.rel, s.defs, s.loc, s.ext, s.bss = lib, name, {}, [], {}, [], {}, {}
def _expr(b, p):
    k = b[p]; p += 1
    if k == 0: return ('c', struct.unpack_from('<I', b, p)[0]), p + 4
    if k in (2, 4, 12, 22): return ({2: 'x', 4: 's', 12: 's', 22: 'e'}[k], struct.unpack_from('<H', b, p)[0]), p + 2
    if 32 <= k <= 60: l, p = _expr(b, p); r, p = _expr(b, p); return (k, l, r), p
    raise ValueError('expression %d' % k)
def _flat(e):
    """an expression as (symbol number, section number, addend)"""
    if e[0] == 'c': return None, None, e[1]
    if e[0] == 'x': return e[1], None, 0
    if e[0] == 's': return None, e[1], 0
    if e[0] == 44:
        a, b = _flat(e[1]), _flat(e[2]); return a[0] if a[0] is not None else b[0], a[1] if a[1] is not None else b[1], (a[2] + b[2]) & 0xffffffff
    raise ValueError('operation %s' % (e[0],))
def parse_obj(b, lib, name):
    o = Obj(lib, name); p = 6 if b[:3] == b'LNK' else 0; cur = 0; start = 0
    if b[:3] != b'LNK': raise ValueError('no OBJ')
    p = 4; U = lambda f: struct.unpack_from('<' + f, b, p)
    def text(q): n = b[q]; return b[q + 1:q + 1 + n].decode('latin1'), q + 1 + n
    sec = lambda n: o.secs.setdefault(n, ['', bytearray()])
    while p < len(b):
        k = b[p]; p += 1
        if k == 0: break
        if k == 2: n, = U('H'); start = len(sec(cur)[1]); sec(cur)[1].extend(b[p + 2:p + 2 + n]); p += 2 + n
        elif k == 6: cur, = U('H'); p += 2; start = len(sec(cur)[1])
        elif k == 8: n, = U('I'); start = len(sec(cur)[1]); sec(cur)[1].extend(bytes(n)); p += 4
        elif k == 10:
            t, off = U('BH'); e, p = _expr(b, p + 3)
            try: o.rel.append((cur, start + off, t) + _flat(e))
            except ValueError: o.rel.append((cur, start + off, t, None, None, None))
        elif k == 12: n, s, off = U('HHI'); nm, p = text(p + 8); o.ext[n] = nm; o.defs[nm] = (s, off)
        elif k == 14: n, = U('H'); o.ext[n], p = text(p + 2)
        elif k == 16: n, g, al = U('HHB'); nm, p = text(p + 5); sec(n)[0] = nm
        elif k == 18: s, off = U('HI'); nm, p = text(p + 6); o.loc.append((nm, s, off))
        elif k == 20: nm, p = text(p + 3)
        elif k == 28: nm, p = text(p + 2)
        elif k == 46: p += 1
        elif k == 48: n, s, z = U('HHI'); nm, p = text(p + 8); o.ext[n] = nm; o.bss[nm] = z
        elif k in (50, 60): p += 2
        elif k == 52: p += 3
        elif k == 54: p += 4
        elif k == 56: p += 6
        elif k == 58: p += 8
        else: raise ValueError('record %d at %x' % (k, p - 1))
    o.rel = [(s, off, t, o.ext.get(x) if x is not None else None, sc, add) for s, off, t, x, sc, add in o.rel]
    return o
def parse_lib(path):
    b = open(path, 'rb').read(); lib = path.replace('\\', '/').split('/')[-1].upper(); out = []
    if b[:3] == b'LNK': return [parse_obj(b, lib, lib)]
    if b[:3] != b'LIB': raise ValueError(path + ': no LIB')
    p = 4
    while p + 20 <= len(b):
        nm = b[p:p + 8].decode('latin1').strip(); _, off, size = struct.unpack_from('<III', b, p + 8)
        if not size: break
        out.append(parse_obj(b[p + off:p + size], lib, nm + '.OBJ')); p += size
    return out
if __name__ == '__main__':
    import sys
    for f in sys.argv[1:]:
        L = parse_lib(f); print(f, len(L), 'objects', sum(len(o.rel) for o in L), 'relocations', sorted({r[2] for o in L for r in o.rel}))
