"""Map addresses of one release's Default.xbe to another release's.

The port's hooks name functions, return addresses and globals of the USA
Rev 1 executable. Another release is the same source built again, so the
same code is there at other addresses. This finds where:

  code   the function holding the address is matched by its instructions,
         with every operand that is an address (and every call or jump
         distance) left out of the comparison; the address is then the same
         instruction of the match.
  data   every instruction of the first executable that names the address
         is found in the second the same way, and its operand read there.
         An address nothing names directly is taken from the nearest one
         below it that is named (the same object, the same offset).

usage: revmap.py FROM.xbe FROM_functions TO.xbe ADDR [ADDR ...]
       revmap.py FROM.xbe FROM_functions TO.xbe --file source.cpp
FROM_functions lists the first executable's functions: the recompiler's
generated/game/x86_func_mapping.cpp, or a JSON list of {"start", "end"}.
Prints one "from to how" line per address; "?" where it could not tell.
scripts/rev0_map.py uses this to keep game/config/rev0_map.txt complete.
"""
import bisect
import json
import re
import struct
import sys
from collections import Counter

import capstone

MD = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
MD.detail = True
CODE = ('.text', 'XGRPH', 'DSOUND', 'D3D', 'XPP', 'DOLBY')   # the linker marks .rdata executable too


class Image:
    def __init__(self, path):
        d = open(path, 'rb').read()
        self.base, = struct.unpack_from('<I', d, 0x104)
        self.size, = struct.unpack_from('<I', d, 0x10C)
        nsec, secs = struct.unpack_from('<II', d, 0x11C)
        self.sections = []
        for i in range(nsec):
            o = secs - self.base + i * 0x38
            flags, va, vs, ra, rs, na = struct.unpack_from('<IIIIII', d, o)
            name = d[na - self.base:d.index(b'\0', na - self.base)].decode()
            self.sections.append((name, va, vs, d[ra:ra + rs], flags))
        self.end = self.base + self.size

    def code_sections(self):
        return [s for s in self.sections if s[0] in CODE]

    def section_of(self, va):
        for s in self.sections:
            if s[1] <= va < s[1] + len(s[3]):
                return s
        return None

    def read(self, va, n):
        s = self.section_of(va)
        if not s:
            return b''
        return s[3][va - s[1]:va - s[1] + n]

    def is_addr(self, v):
        return self.base + 0x1000 <= v < self.end


def insns(img, va, limit_bytes=4096, limit=400):
    """Instructions from va, each (address, bytes, mask) -- mask marks the
    bytes that are an address or a near call/jump distance."""
    out = []
    code = img.read(va, limit_bytes)
    for ins in MD.disasm(code, va):
        b = bytes(ins.bytes)
        mask = bytearray(len(b))
        if ins.disp_size == 4 and img.is_addr(ins.disp & 0xFFFFFFFF):
            mask[ins.disp_offset:ins.disp_offset + 4] = b'\1\1\1\1'
        if ins.imm_size == 4:
            rel = ins.group(capstone.CS_GRP_CALL) or ins.group(capstone.CS_GRP_JUMP)
            v, = struct.unpack_from('<I', b, ins.imm_offset)
            if rel or img.is_addr(v):
                mask[ins.imm_offset:ins.imm_offset + 4] = b'\1\1\1\1'
        out.append((ins.address, b, bytes(mask), ins))
        if len(out) >= limit:
            break
    return out


def pattern(seq):
    parts = []
    for _, b, mask, _ in seq:
        for x, m in zip(b, mask):
            parts.append(b'.' if m else re.escape(bytes([x])))
    return re.compile(b''.join(parts), re.S)


class Mapper:
    def __init__(self, a, funcs, b):
        self.a, self.b = a, b
        self.starts = sorted(int(f['start'], 16) for f in funcs)
        self.ends = {int(f['start'], 16): int(f['end'], 16) for f in funcs}
        self.fcache = {}

    def func_of(self, va):
        i = bisect.bisect_right(self.starts, va) - 1
        if i < 0:
            return None
        s = self.starts[i]
        return s if va < max(self.ends[s], s + 1) else None

    def match_run(self, va, want=10, most=120):
        """Where the instructions from va are in the other image, if in one place."""
        seq = insns(self.a, va, limit=most)
        n = min(want, len(seq))
        while n <= len(seq) and n > 0:
            pat = pattern(seq[:n])
            hits = []
            for name, sva, _, data, _ in self.b.code_sections():
                for m in pat.finditer(data):
                    hits.append(sva + m.start())
                    if len(hits) > 1:
                        break
                if len(hits) > 1:
                    break
            if len(hits) == 1:
                return hits[0]
            if not hits:
                return None
            if n == len(seq):
                return None
            n = min(len(seq), n * 2)
        return None

    def map_func(self, start):
        if start not in self.fcache:
            self.fcache[start] = self.match_run(start)
        return self.fcache[start]

    def walk(self, start, to_start, target):
        """Step both functions together to `target`; the matching instruction pair."""
        sa = insns(self.a, start, limit_bytes=target - start + 64, limit=100000)
        sb = insns(self.b, to_start, limit_bytes=target - start + 256, limit=100000)
        for (aa, ab, am, ai), (ba, bb, bm, bi) in zip(sa, sb):
            if len(ab) != len(bb) or any(x != y for x, y, m in zip(ab, bb, am) if not m):
                return None
            if aa <= target < aa + len(ab):
                return (aa, ab, ai), (ba, bb, bi)
        return None

    def map_code(self, va):
        f = self.func_of(va)
        if f is not None:
            t = self.map_func(f)
            if t is not None:
                if va == f:
                    return t, 'function'
                pair = self.walk(f, t, va)
                if pair and pair[0][0] == va:
                    return pair[1][0], 'in sub_%08X' % f
        t = self.match_run(va)                 # by what follows the address
        if t is not None:
            return t, 'code after it'
        # a return address: by the call before it and what follows
        for back in (5, 6, 2, 3, 7):
            seq = insns(self.a, va - back, limit=40)
            if seq and seq[0][0] + len(seq[0][1]) == va:
                t = self.match_run(va - back)
                if t is not None:
                    return t + back, 'code around it'
        votes = Counter()                      # by the calls made to it
        for name, sva, _, data, _ in self.a.code_sections():
            for m in re.finditer(b'[\xE8\xE9]', data):
                at = m.start()
                if at + 5 > len(data):
                    break
                if (sva + at + 5 + struct.unpack_from('<i', data, at + 1)[0]) & 0xFFFFFFFF != va:
                    continue
                f = self.func_of(sva + at)
                t = self.map_func(f) if f is not None else None
                pair = self.walk(f, t, sva + at) if t is not None else None
                if pair and pair[0][0] == sva + at and len(pair[1][1]) == 5:
                    votes[(pair[1][0] + 5 + struct.unpack_from('<i', pair[1][1], 1)[0]) & 0xFFFFFFFF] += 1
        if votes:
            (best, n), total = votes.most_common(1)[0], sum(votes.values())
            return best, 'CHANGED CODE; called by %d of %d matched calls' % (n, total)
        return None, '?'

    def refs(self, va):
        needle = struct.pack('<I', va)
        for name, sva, _, data, _ in self.a.code_sections():
            at = data.find(needle)
            while at >= 0:
                yield sva + at
                at = data.find(needle, at + 1)

    def map_data_direct(self, va):
        votes = Counter()
        tried = 0
        for p in self.refs(va):
            f = self.func_of(p)
            if f is None:
                continue
            tried += 1
            if tried > 60:
                break
            t = self.map_func(f)
            if t is None:
                continue
            pair = self.walk(f, t, p)
            if not pair:
                continue
            (aa, ab, _), (ba, bb, _) = pair
            off = p - aa
            if off + 4 <= len(bb):
                votes[struct.unpack_from('<I', bb, off)[0]] += 1
        return votes

    def map_data(self, va):
        votes = self.map_data_direct(va)
        if votes:
            (best, n), total = votes.most_common(1)[0], sum(votes.values())
            return best, 'named by %d of %d matched instructions' % (n, total)
        for back in range(4, 0x400, 4):         # the same object, lower down
            votes = self.map_data_direct(va - back)
            if votes:
                (best, n), total = votes.most_common(1)[0], sum(votes.values())
                return best + back, 'from %08X (+0x%X), %d of %d' % (va - back, back, n, total)
        return None, '?'

    def map(self, va):
        s = self.a.section_of(va)
        if s and s[0] in CODE:
            return self.map_code(va)
        return self.map_data(va)


def load_functions(path):
    """The functions of an executable as [{'start': hex, 'end': hex}], from JSON or x86_func_mapping.cpp."""
    text = open(path, encoding='latin-1').read()
    if path.endswith('.json'):
        return json.loads(text)
    starts = sorted({int(x, 16) for x in re.findall(r'\{0x([0-9A-Fa-f]+)u, sub_', text)})
    return [{'start': '%X' % s, 'end': '%X' % e} for s, e in zip(starts, starts[1:] + [starts[-1] + 1])]


def main():
    a = Image(sys.argv[1])
    funcs = load_functions(sys.argv[2])
    b = Image(sys.argv[3])
    m = Mapper(a, funcs, b)
    if sys.argv[4] == '--file':
        text = open(sys.argv[5], encoding='latin-1').read()
        addrs = sorted({int(x, 16) for x in re.findall(r'(?:0x|sub_)(00[0-3][0-9A-Fa-f]{5})(?![0-9A-Fa-f])', text)}
                       | {int(x, 16) for x in re.findall(r'0x([0-3][0-9A-Fa-f]{5})(?![0-9A-Fa-f])', text)})
        addrs = [x for x in addrs if a.is_addr(x)]
    else:
        addrs = [int(x, 16) for x in sys.argv[4:]]
    for va in addrs:
        t, how = m.map(va)
        print('%08X %s %s' % (va, '%08X' % t if t is not None else '?', how))



def verify(m, start):
    """How far a function is the same in both images: (same bytes, its length, first difference)."""
    t = m.map_func(start)
    if t is None:
        return None
    end = m.ends.get(start, start)
    sa = insns(m.a, start, limit_bytes=end - start + 16, limit=100000)
    sb = insns(m.b, t, limit_bytes=end - start + 64, limit=100000)
    for (aa, ab, am, ai), (ba, bb, bm, bi) in zip(sa, sb):
        if aa >= end:
            break
        if len(ab) != len(bb) or any(x != y for x, y, k in zip(ab, bb, am) if not k):
            return aa - start, end - start, '%08X %s %s | %08X %s %s' % (aa, ai.mnemonic, ai.op_str, ba, bi.mnemonic, bi.op_str)
    return end - start, end - start, None


if __name__ == '__main__':
    main()
