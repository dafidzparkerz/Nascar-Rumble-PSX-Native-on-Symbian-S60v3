#!/usr/bin/env python3
"""psyqid.py <PS-X EXE> [-o syms.txt] [-v]: finds the functions and variables of Sony's PsyQ library in a game.
Two sources of patterns, both the user's own files and never part of this repository (PSYQ_LIBS, PSYQ_SIGS):
  the .LIB files of an SDK (exact, with relocations: they also tell who calls whom and where the variables lie),
  the patterns of the Ghidra plug-in ghidra_psx_ldr (versions 2.6 to 4.7, names only).
Several functions have the very same bytes (SpuInit and SsStart only differ in what they call), so a name is only given when calls and variables agree with it.
Output, one line each: address size kind name object how.  kind: F function, V variable, S start of an object's data section, ? = several names possible (joined by |)"""
import sys, os, re, struct, json, glob, collections, pickle, hashlib
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import psylib
from psylib import HI, LO, JAL
HOME = os.path.expanduser('~'); HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LIBS = os.environ.get('PSYQ_LIBS', os.path.expanduser('~') + '/projek-s60v3/mgs/psyq_sdk/psyq_*/lib')
SIGS = os.environ.get('PSYQ_SIGS', HOME + '/tools/ghidra/ghidra_11.1.2_PUBLIC/Ghidra/Extensions/ghidra_psx_ldr/data/psyq')
s16 = lambda x: (x & 0xffff) - ((x & 0x8000) << 1)
FORMAT = 4                  # to be raised when what patterns() makes changes
class Pat:
    """one object file's code: words, masks, names by offset, references"""
    __slots__ = 'obj ver W M defs refs exact solid n key'.split()
def finish(p):
    n = len(p.W)
    while n > 1 and p.W[n - 1] == 0 and p.M[n - 1] == 0xffffffff and p.W[n - 2] == 0 and p.M[n - 2] == 0xffffffff: n -= 1     # padding
    p.W, p.M, p.n = tuple(p.W[:n]), tuple(p.M[:n]), n; p.solid = sum(m == 0xffffffff and w != 0 for w, m in zip(p.W, p.M)); p.key = (p.W, p.M); return p
def from_lib(o, ver):
    t = next((n for n, s in o.secs.items() if s[0] == '.text' and len(s[1]) >= 8), None)
    if t is None: return None
    p = Pat(); p.obj = o.lib + '/' + o.name; p.ver = {ver}; p.exact = True; b = bytes(o.secs[t][1]); n = len(b) // 4
    p.W = list(struct.unpack('<%dI' % n, b[:n * 4])); p.M = [0xffffffff] * n; p.refs = []; his = {}
    for s, off, ty, sym, sec, add in o.rel:
        if s != t or off // 4 >= n: continue
        i = off // 4; m = 0xfc000000 if ty == JAL else 0xffff0000 if ty != psylib.WORD else 0; p.M[i] &= m; p.W[i] &= m
        if add is None: continue
        who = sym if sym is not None else ('.text' if sec == t else p.obj + ':' + (o.secs[sec][0] if sec in o.secs else '?'))
        if ty == JAL: p.refs.append((JAL, i, i, who, add))
        elif ty == HI: his[(sym, sec, add)] = i
        elif ty == LO:
            h = his.get((sym, sec, add))
            if h is not None: p.refs.append((LO, h, i, who, add))
    p.defs = {off: nm for nm, (s, off) in o.defs.items() if s == t}
    for nm, s, off in o.loc:
        if s == t: p.defs.setdefault(off, nm)
    return finish(p)
def slices(p):
    """every function of an object as a pattern of its own: other versions of the library have the same function in another object"""
    cut = sorted(o for o in p.defs if o % 4 == 0 and o // 4 < p.n) + [p.n * 4]; out = []
    if len(cut) < 3 and cut[0] == 0: return out
    for a, b in zip(cut, cut[1:]):
        q = Pat(); i, j = a // 4, b // 4; q.obj = p.obj + '#' + p.defs[a]; q.ver = set(p.ver); q.exact = True; q.W, q.M = list(p.W[i:j]), list(p.M[i:j]); q.defs = {0: p.defs[a]}; q.refs = []
        if j - i < 2: continue
        for ty, h, l, who, add in p.refs:
            if not (i <= h < j and i <= l < j): continue
            if who == '.text':
                if add not in p.defs: continue
                who, add = p.defs[add], 0
            q.refs.append((ty, h - i, l - i, who, add))
        out.append(finish(q))
    return out
def from_sig(j, lib, ver):
    if 'sig' not in j: return None
    t = j['sig'].split(); p = Pat(); p.obj = lib + '/' + j['name']; p.ver = {ver}; p.exact = False; p.refs = []; p.W = []; p.M = []
    for i in range(0, len(t) // 4 * 4, 4):
        q = t[i:i + 4]; p.W.append(sum(0 if x == '??' else int(x, 16) << 8 * k for k, x in enumerate(q))); p.M.append(sum(0 if x == '??' else 255 << 8 * k for k, x in enumerate(q)))
    if len(p.W) < 2: return None
    p.defs = {l['offset']: l['name'] for l in j['labels'] if not re.match('(loc|text)_[0-9A-F]+$', l['name'])}; return finish(p)
def patterns():
    files = sorted(glob.glob(LIBS + '/*.[lL][iI][bB]') + glob.glob(LIBS + '/*.[oO][bB][jJ]')); sig = sorted(glob.glob(SIGS + '/[0-9]*/*.json'))
    if not files: print('warning: no .LIB files at', LIBS, '- many names will stay open')
    tag = hashlib.md5(repr([(f, os.path.getmtime(f)) for f in files + sig] + [FORMAT]).encode()).hexdigest(); cache = HERE + '/build/patterns.pickle'
    try:
        t, P = pickle.load(open(cache, 'rb'))
        if t == tag: return P
    except (OSError, ValueError, EOFError, AttributeError, pickle.UnpicklingError): pass
    P = {}
    def add(p):
        if p is None: return
        k = (p.key, p.obj, p.exact, tuple(sorted(p.defs.items())), tuple(p.refs))
        if k in P: P[k].ver |= p.ver
        else: P[k] = p
    for f in files:
        v = re.search(r'psyq_(\d)\.(\d)', f); v = v[1] + v[2] + '0' if v else 'sdk'
        try:
            for o in psylib.parse_lib(f):
                q = from_lib(o, v); add(q)
                for x in slices(q) if q else (): add(x)
        except ValueError as e: print('warning:', e)
    for f in sig:
        lib = os.path.basename(f)[:-5]
        for j in json.load(open(f)): add(from_sig(j, lib, f.split('/')[-2]))
    P = list(P.values()); os.makedirs(HERE + '/build', exist_ok=True); pickle.dump((tag, P), open(cache, 'wb')); return P
class Exe:
    def __init__(s, path):
        b = open(path, 'rb').read()
        if b[:8] != b'PS-X EXE': raise SystemExit(path + ': no PS-X EXE')
        s.pc, = struct.unpack_from('<I', b, 16); s.base, n = struct.unpack_from('<II', b, 24); s.b = b[2048:2048 + n]; s.b = s.b[:len(s.b) // 4 * 4]; s.W = struct.unpack('<%dI' % (len(s.b) // 4), s.b)
def scan(exe, P):
    """word index -> patterns that fit there"""
    by = {}; hits = collections.defaultdict(list)
    for p in P: by.setdefault(p.key, []).append(p)
    N = len(exe.W)
    for (W, M), ps in by.items():
        best = (0, 0, 0); i = 0; n = len(W)                 # the longest piece without a gap is looked for first
        while i < n:
            if M[i] != 0xffffffff: i += 1; continue
            j = i
            while j < n and M[j] == 0xffffffff: j += 1
            z = sum(w != 0 for w in W[i:j])
            if z > best[0]: best = (z, i, j)
            i = j
        z, i, j = best
        if not z: continue
        j = min(j, i + 24); lit = struct.pack('<%dI' % (j - i), *W[i:j]); q = exe.b.find(lit)
        while q >= 0:
            a = q // 4 - i
            if q & 3 == 0 and a >= 0 and a + n <= N and all((x & m) == w for x, m, w in zip(exe.W[a:a + n], M, W)): hits[a].extend(ps)
            q = exe.b.find(lit, q + 1)
    return hits
def value(exe, a, ref):
    ty, h, l, who, add = ref
    if ty == JAL: v = 0x80000000 | (exe.W[a + h] & 0x3ffffff) << 2
    else: v = ((exe.W[a + h] & 0xffff) << 16) + s16(exe.W[a + l])
    return (v - add) & 0xffffffff
def thunk(p): return any(w in (0x240a00a0, 0x240a00b0, 0x240a00c0) for w in p.W[:3])
def identify(path, verbose=False):
    exe = Exe(path); hits = scan(exe, patterns()); taken = {}; places = {}
    A = lambda i: exe.base + 4 * i
    # the longest fit wins a place; what is too short to tell needs a caller that names it
    for a, ps in sorted(hits.items(), key=lambda t: -max(p.solid for p in t[1])):
        n = max(p.solid for p in ps); ps = [p for p in ps if p.solid == n]; m = max(p.n for p in ps); ps = [p for p in ps if p.n == m]
        if any(i in taken for i in range(a, a + m)): continue
        for i in range(a, a + m): taken[i] = a
        places[a] = ps
    G = {}; chosen = {}
    def score(a, p):
        good = bad = 0
        for r in p.refs:
            if r[3] == '.text': good, bad = (good + 1, bad) if value(exe, a, r) == A(a) else (good, bad + 3); continue
            g = G.get(r[3])
            if g is not None: v = value(exe, a, r); good += v == g; bad += v != g
        for off, nm in p.defs.items():
            g = G.get(nm)
            if g is not None and g == A(a) + off: good += 2
        return good - 3 * bad
    names = lambda ps: {tuple(sorted(p.defs.items())) for p in ps}
    for turn in range(12):
        votes = collections.defaultdict(collections.Counter)
        vers = collections.Counter(v for ps in chosen.values() for v in set().union(*[p.ver for p in ps]))
        new = {}
        for a, ps in places.items():
            S = [(score(a, p), p.exact, p) for p in ps]; top = max(s for s, _, _ in S); best = [p for s, _, p in S if s == top]
            if any(p.exact for p in best): best = [p for p in best if p.exact]
            real = [p for p in best if not all('_OBJ_' in d for d in p.defs.values())] or best
            strong = real[0].solid >= 7 or thunk(real[0]) or (top > 0 and real[0].solid >= 3)
            if strong: new[a] = real
        for a, ps in new.items():
            one = len({p.obj.split('#')[0] for p in ps}) == 1 or len(names(ps)) == 1
            common = set.intersection(*[set(p.defs.items()) for p in ps])
            for off, nm in common:
                if '_OBJ_' not in nm: votes[nm][A(a) + off] += 4
            rs = [set(((r[0], r[3], value(exe, a, r))) for r in p.refs if r[3] != '.text') for p in ps]
            for ty, who, v in (rs[0] if one or len(rs) == 1 else set.intersection(*rs)): votes[who][v] += 1
        G2 = {nm: c.most_common(1)[0][0] for nm, c in votes.items()}
        same = G2 == G and {a: [p.obj for p in ps] for a, ps in new.items()} == {a: [p.obj for p in ps] for a, ps in chosen.items()}
        G, chosen = G2, new
        if same: break
    out = {}; clash = {nm: c for nm, c in votes.items() if len(c) > 1}
    end = exe.base + len(exe.b); text = [a for a in chosen]
    for a, ps in chosen.items():
        offs = collections.defaultdict(set); full = {}
        for p in ps:
            for off, nm in p.defs.items():
                if '_OBJ_' not in nm: offs[off].add(nm)
        marks = sorted(offs) + [ps[0].n * 4]; ob = '|'.join(sorted({p.obj for p in ps})[:3])
        for k, off in enumerate(marks[:-1]):
            nm = sorted(offs[off]); known = [x for x in nm if G.get(x) == A(a) + off and votes[x].most_common(2)[-1][1] < votes[x][A(a) + off] or len(votes[x]) == 1 and G.get(x) == A(a) + off]
            if len(nm) > 1 and len(known) == 1: nm = known
            out[A(a) + off] = (marks[k + 1] - off, 'F' if len(nm) == 1 else '?', '|'.join(nm), ob, 'lib' if ps[0].exact else 'sig')
    for a, ps in places.items():
        if a in chosen or max(p.solid for p in ps) < 3: continue
        S = [(score(a, p), p) for p in ps]; top = max(x for x, _ in S); nm = sorted({n for x, p in S if x == top for o, n in p.defs.items() if o == 0})
        if top >= 0 and 0 < len(nm) < 4: out[A(a)] = (ps[0].n * 4, '~', '|'.join(nm), ps[0].obj, 'weak')
    called = {0x80000000 | (w & 0x3ffffff) << 2 for w in exe.W if w >> 26 == 3}
    for nm, v in G.items():
        if v in out:
            if out[v][1] == '?' and nm in out[v][2].split('|'): out[v] = (out[v][0], 'F', nm, out[v][3], out[v][4] + '+ref')
            continue
        if ':' in nm: out.setdefault((v, nm), (0, 'S', nm, '-', 'ref'))
        else: out.setdefault((v, nm), (0, 'F' if v in called else 'V', nm, '-', 'ref'))
    rows = sorted(((k if isinstance(k, int) else k[0]),) + v for k, v in out.items())
    vers = collections.Counter(v for ps in chosen.values() if len(ps) >= 1 and ps[0].solid > 12 for v in set().union(*[p.ver for p in ps]))
    return exe, rows, clash, vers, len(chosen)
def main():
    a = sys.argv[1:]; o = None
    if '-o' in a: i = a.index('-o'); o = a[i + 1]; del a[i:i + 2]
    v = '-v' in a; a = [x for x in a if x != '-v']
    if len(a) != 1: raise SystemExit(__doc__)
    exe, rows, clash, vers, n = identify(a[0], v); t = ''.join('%08x %d %s %s %s %s\n' % r for r in rows)
    if o: open(o, 'w').write(t)
    elif not v: print(t, end='')
    c = collections.Counter(r[2] for r in rows)
    print('%s: %d objects, %d functions, %d variables, %d data sections, %d open; closest versions %s' % (os.path.basename(a[0]), n, c['F'], c['V'], c['S'], c['?'], ' '.join('%s:%d' % x for x in vers.most_common(4))), file=sys.stderr)
    if v:
        for nm, x in sorted(clash.items()): print('disagreement', nm, ' '.join('%x*%d' % y for y in x.most_common(4)), file=sys.stderr)
if __name__ == '__main__': main()
