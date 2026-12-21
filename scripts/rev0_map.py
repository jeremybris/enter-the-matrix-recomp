"""Keeps game/config/rev0_map.txt complete: finds every Rev 1 address the hooks (game/src/game) and
game/config/game.toml name that the map does not have yet, and prints the line to add for each.

The first USA release's executable is built from copies of those files with the addresses replaced
(game/tools/rev0/rev0_sources.cpp), and that build stops at an address the map lacks. Run this then, read what it
says about each address, and add the lines to the map. It needs both executables (game/assets/default.xbe and
game/assets/rev0/default.xbe), a finished Rev 1 build (game/generated/game/x86_func_mapping.cpp) and capstone.

A line it prints is safe to add as it is when the note says "function", "in sub_...", "code after it", "XDK library
code" or "named by N of N" with both numbers the same. Anything else it marks CHECK: the function holding the address
differs between the releases, or nothing names the address, so look at both before adding it. A value that is a plain
number and only looks like an address goes in as "<value>  =  a number, not an address".

usage: python scripts/rev0_map.py [--all]     --all prints every address again, to compare with the map
"""
import glob, os, re, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import revmap

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'game')
LIBRARIES = ('XGRPH', 'DSOUND', 'D3D', 'XPP')


def main():
    a = revmap.Image(os.path.join(ROOT, 'assets', 'default.xbe'))
    b = revmap.Image(os.path.join(ROOT, 'assets', 'rev0', 'default.xbe'))
    m = revmap.Mapper(a, revmap.load_functions(os.path.join(ROOT, 'generated', 'game', 'x86_func_mapping.cpp')), b)
    have = set()
    map_path = os.path.join(ROOT, 'config', 'rev0_map.txt')
    for line in open(map_path):
        p = line.split('#')[0].split()
        if len(p) >= 2:
            have.add(int(p[0], 16))
    files = sorted(glob.glob(os.path.join(ROOT, 'src', 'game', '*.*'))) + [os.path.join(ROOT, 'config', 'game.toml')]
    uses = {}
    for f in files:
        text = open(f, encoding='utf-8', errors='replace').read()
        code = re.sub(r'#[^\n]*', '', text) if f.endswith('.toml') else \
            re.sub(r'//[^\n]*', '', re.sub(r'/\*.*?\*/', '', text, flags=re.S))
        found = re.findall(r'(?:0[xX]|sub_)0*([0-9A-Fa-f]{5,8})\b', code)
        found += re.findall(r'(?<![0-9A-Za-z_])(00[0-9A-Fa-f]{6})(?![0-9A-Za-z_])', code)
        for x in found:
            v = int(x, 16)
            if a.base + 0x1000 <= v < a.end:
                uses.setdefault(v, set()).add(os.path.basename(f))
    everything = '--all' in sys.argv
    missing = 0
    for v in sorted(uses):
        if v in have and not everything:
            continue
        missing += v not in have
        t, how = m.map(v)
        sec = a.section_of(v)
        ok = t is not None
        if sec and sec[0] in LIBRARIES:
            # the XDK libraries are the same code in both, 0x9000 higher in the first release; one Direct3D function
            # is 16 bytes longer there (0x2F9BC0), so what follows it is 0x9010 higher
            lib = v + (0x9010 if sec[0] == 'D3D' and v >= 0x2F9CC0 else 0x9000)
            if how.startswith('named by'):
                ok = t == lib
            else:
                sa, sb = revmap.insns(a, v, limit=8), revmap.insns(b, lib, limit=8)
                ok = all(len(x[1]) == len(y[1]) and all(p == q for p, q, k in zip(x[1], y[1], x[2]) if not k)
                         for x, y in zip(sa, sb))
                t, how = lib, 'XDK library code, %s higher in the first release' % hex(lib - v)
        elif ok and sec and sec[0] in revmap.CODE:
            if how == 'function' or how.startswith('in sub_'):
                r = revmap.verify(m, m.func_of(v))
                if r is None or r[2] is not None:
                    ok = False
                    how += '; the function differs at +%d: %s' % (r[0], r[2]) if r else '; the function differs'
            elif how != 'code after it':
                ok = False
        elif ok:
            n = re.match(r'named by (\d+) of (\d+)', how)
            ok = bool(n) and n.group(1) == n.group(2)
        print('%08X  %-8s  %s%s    <- %s' % (v, '%08X' % t if t is not None else '?', '' if ok else 'CHECK: ', how,
                                           ', '.join(sorted(uses[v]))))
    print('%d addresses in use, %d not in the map' % (len(uses), missing), file=sys.stderr)


main()
