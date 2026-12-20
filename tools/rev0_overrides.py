"""Write the first release's copy of src/etm_overrides.c.

The hooks are written against the USA Rev 1 executable. src/rev0_map.txt says
where each function, return address and global they name is in the first USA
release; this applies it, so there is one set of hooks to maintain. The copy
goes beside that release's generated code and is what its build compiles and
what the recompiler is told to leave out (--exclude-manual).

An address the table has no answer for stops this with an error, unless the
line is in a part the first release does not compile (#ifndef ETM_REV0).
Lines that are the first release's own (#ifdef ETM_REV0) are left as they are.

usage: rev0_overrides.py src/etm_overrides.c src/rev0_map.txt OUT.c
"""
import re
import sys

LO, HI = 0x00011000, 0x003A95C0          # the Rev 1 image


def main():
    src, table, out = sys.argv[1:4]
    m = {}
    for line in open(table):
        if line.startswith('#') or not line.strip():
            continue
        a, b = line.split()[:2]
        m[int(a, 16)] = None if b == '?' else int(b, 16)

    text = open(src, encoding='latin-1', newline='').read()
    bad = []
    off = 0          # 1: Rev 1 only (not compiled here), 2: first release only
    kind = 0         # which #if opened the block: 1 #ifndef ETM_REV0, 2 #ifdef ETM_REV0
    res = []
    for n, line in enumerate(text.split('\n'), 1):
        s = line.strip()
        if s.startswith('#ifndef ETM_REV0'):
            kind = off = 1
        elif s.startswith('#ifdef ETM_REV0'):
            kind = off = 2
        elif kind and s.startswith('#else'):
            off = 3 - off
        elif kind and s.startswith('#endif'):
            kind = off = 0
        if off == 2:                     # already the first release's own
            res.append(line)
            continue
        code = re.sub(r'/\*.*?\*/', '', line)
        code = code.split('/*')[0] if not s.startswith('*') else ''

        def fix(mo, strict):
            v = int(mo.group(2), 16)
            if not LO <= v < HI:
                return mo.group(0)
            t = m.get(v)
            if t is None:
                if strict and not off:
                    bad.append('%s:%d: %s has no place in the first release' % (src, n, mo.group(0)))
                return mo.group(0)
            return '%s%0*X' % (mo.group(1), len(mo.group(2)), t)

        pat = r'\b(0x|sub_)(00[0-3][0-9A-Fa-f]{5}|[1-3][0-9A-Fa-f]{5})(?![0-9A-Fa-f])'
        re.sub(pat, lambda mo: fix(mo, True), code)             # check the code only
        res.append(re.sub(pat, lambda mo: fix(mo, False), line))
    if bad:
        sys.exit('\n'.join(bad))
    text = '\n'.join(res).replace('"recomp/gen/recomp_funcs.h"', '"recomp_funcs.h"')
    head = '/* MADE BY tools/rev0_overrides.py FROM src/etm_overrides.c -- edit that, not this. */\n'
    open(out, 'w', encoding='latin-1', newline='').write(head + text)


if __name__ == '__main__':
    main()
