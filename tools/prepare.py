#!/usr/bin/env python3
"""prepare.py GAME DISC: takes what the build needs out of your own disc (a .cue, a .bin of 2352 byte sectors, or the folder with them) into build/GAME, which is never published.
A GAME that is not in games/ yet gets a first game.json, game.h and game.c there, filled in as far as the program itself tells."""
import sys, os, re, struct, json, glob
HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__))); sys.path.insert(0, HERE + '/tools'); import psyqid
class Disc:
    def __init__(s, path):
        s.f = open(path, 'rb'); s.n = os.path.getsize(path) // 2352
        if s.f.read(12) != b'\0' + b'\xff' * 10 + b'\0': raise SystemExit(path + ': not an image with 2352 byte sectors')
    def rd(s, lba, size):
        b = bytearray()
        while len(b) < size:
            s.f.seek(lba * 2352); x = s.f.read(2352)
            if len(x) < 2352: raise SystemExit('the image ends at sector %d' % lba)
            b += x[24:2072]; lba += 1
        return bytes(b[:size])
    def files(s):
        v = s.rd(16, 2048); out = {}
        if v[1:6] != b'CD001': raise SystemExit('no file system on this disc')
        def walk(lba, size, path, deep):
            d = s.rd(lba, size); p = 0
            while p < len(d):
                l = d[p]
                if not l: p = (p // 2048 + 1) * 2048; continue
                e, = struct.unpack_from('<I', d, p + 2); z, = struct.unpack_from('<I', d, p + 10); n = d[p + 33:p + 33 + d[p + 32]]; fl = d[p + 25]; p += l
                if n in (b'\0', b'\1'): continue
                n = n.decode('ascii', 'replace').split(';')[0]
                if '/' in n or '\0' in n or n in ('', '.', '..'): raise SystemExit('bad file name on the disc')
                if fl & 2:
                    if deep < 8: walk(e, z, path + n + '/', deep + 1)
                else: out[path + n] = (e, z)
        walk(struct.unpack_from('<I', v, 158)[0], struct.unpack_from('<I', v, 166)[0], '', 0); return out
def tracks(p):
    if os.path.isdir(p):
        c = glob.glob(glob.escape(p) + '/*.[cC][uU][eE]'); b = sorted(glob.glob(glob.escape(p) + '/*.[bB][iI][nN]'), key=lambda x: (len(x), x))
        if len(c) == 1: p = c[0]
        elif b: return b
        else: raise SystemExit('no .cue and no .bin in ' + p)
    if p.lower().endswith('.cue'):
        n = re.findall(r'^\s*FILE\s+"?(.+?)"?\s+BINARY', open(p, encoding='utf-8', errors='replace').read(), re.M | re.I); r = [os.path.join(os.path.dirname(p), os.path.basename(x.replace('\\', '/'))) for x in n]
        miss = [x for x in r if not os.path.exists(x)]
        if miss or not r: raise SystemExit('named in the .cue but not there: ' + ', '.join(miss))
        return r
    return [p]
def limits(exe):
    """first and last address of the program's code: where the targets of its calls lie"""
    W, B = exe.W, exe.base; end = B + 4 * len(W); T = sorted({t for w in W if w >> 26 == 3 for t in [0x80000000 | (w & 0x3ffffff) << 2] if B <= t < end})
    ok = lambda a: W[(a - B) >> 2] != 0 and (W[(a - B) >> 2] >> 16 == 0x27bd or W[(a - B) >> 2] >> 26 in (0, 2, 3, 4, 5, 8, 9, 10, 11, 12, 13, 15, 16, 18, 32, 33, 35, 36, 37, 40, 41, 43))
    T = [t for t in T if ok(t)]; lo = T[0]; hi = T[-1]
    isjr = lambda w: w & 0xfc1fffff == 8                                # jr of any register: the BIOS stubs end with jr t2
    a = hi
    while a < end - 4 and not isjr(W[(a - B) >> 2]): a += 4
    a += 8
    while a < end - 16:                                                 # and more of them after
        b = a
        while b < end - 8 and W[(b - B) >> 2] == 0 and b - a < 16: b += 4
        if W[(b - B) >> 2] >> 16 != 0x27bd or not W[(b - B) >> 2] & 0x8000: break
        while b < end - 8 and not isjr(W[(b - B) >> 2]): b += 4
        a = b + 8
    return lo, a
def newgame(name, disc, files, exe, lba, path):
    E = psyqid.Exe(path); lo, hi = limits(E); _, rows, _, vers, n = psyqid.identify(path); at = {x: r[0] for r in rows for x in r[3].split('|')}
    d = HERE + '/games/' + name; os.makedirs(d); lib = 'ds' if 'DsInit' in at else 'cd'; m = re.match(r'([A-Z]{4})[_-](\d{3})\.?(\d{2})', exe)
    j = {'title': name, 'id': '%s-%s%s' % m.groups() if m else exe, 'exe': exe, 'disc': lib, 'textstart': '%x' % lo, 'textend': '%x' % hi}
    if lba != 24: j['exelba'] = lba
    open(d + '/game.json', 'w').write(json.dumps(j, indent=1) + '\n')
    open(d + '/game.h', 'w').write('/* %s: what differs from the engine\'s usual ways. All that can be set: engine/src/defaults.h */\n#ifndef GAME_H\n#define GAME_H\n%s#include "defaults.h"\n#endif\n' % (name, '#define GAME_DISC "ds.c"\n' if lib == 'ds' else ''))
    open(d + '/game.c', 'w').write(open(HERE + '/engine/template.c').read().replace('@NAME@', name))
    print('new game: %d objects of the library known, PsyQ near %s, %s; code %x to %x. Now look at games/%s' % (n, vers.most_common(1)[0][0] if vers else '?', 'lib' + lib, lo, hi, name))
def main():
    if len(sys.argv) != 3 or not re.fullmatch(r'[a-z0-9]+', sys.argv[1]): raise SystemExit(__doc__)
    g = sys.argv[1]; T = tracks(sys.argv[2]); D = Disc(T[0]); F = D.files(); B = HERE + '/build/' + g; out = B + '/files'
    if os.path.islink(out): os.unlink(out)
    for x in ('files', 'disc/card', 'disc/states', 'gen'): os.makedirs(B + '/' + x, exist_ok=True)
    for i, t in enumerate(T):
        p = '%s/disc/track%d.bin' % (B, i + 1)
        if os.path.islink(p): os.unlink(p)
        os.symlink(os.path.abspath(t), p)
    c = D.rd(*F['SYSTEM.CNF']).decode('latin1') if 'SYSTEM.CNF' in F else ''; m = re.search(r'BOOT\s*=\s*cdrom:\\*([^;\s]+)', c, re.I); exe = m[1].replace('\\', '/') if m else 'PSX.EXE'
    exe = next((n for n in F if n.upper() == exe.upper()), None)
    if not exe: raise SystemExit('the program named in SYSTEM.CNF is not on the disc')
    def put(n, b):
        p = os.path.join(out, n); os.makedirs(os.path.dirname(p), exist_ok=True); open(p, 'wb').write(b)
    put(exe, D.rd(*F[exe])); open(B + '/disc.txt', 'w').write(''.join('%7d %10d %s\n' % (F[n] + (n,)) for n in F))
    if not os.path.exists('%s/games/%s/game.json' % (HERE, g)): newgame(g, D, F, exe, F[exe][0], out + '/' + exe)
    j = json.load(open('%s/games/%s/game.json' % (HERE, g)))
    if j['exe'] != exe: raise SystemExit('this is not the disc %s: its program is %s' % (j['id'], exe))
    for o in j.get('overlays', []): put(o['file'], D.rd(o['lba'][0], o['bytes']) if 'bytes' in o else D.rd(*F[o['file']]))
    print('%s: %d track(s), %d files on the disc, %d overlays' % (g, len(T), len(F), len(j.get('overlays', []))))
if __name__ == '__main__': main()
