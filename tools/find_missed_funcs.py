"""Find code addresses referenced from data (or as immediates) that the disassembler
did not detect as function starts.

usage: find_missed_funcs.py <xbe> <functions.json> [--write seeds.json]

A candidate is a dword anywhere in the image whose value lands in a code section,
is not a known function start, and looks like a function entry: the bytes before it
are padding or a return, and the bytes at it decode as a plausible prologue.
"""
import bisect
import json
import struct
import sys

CODE_SECTIONS = {".text", "XGRPH", "DSOUND", "D3D", "XPP", "DOLBY"}
PAD = {0xCC, 0x90, 0xC3}
# first bytes that commonly open a function
ENTRY = (
    b"\x55\x8b\xec", b"\x53", b"\x56", b"\x57", b"\x51", b"\x83\xec", b"\x81\xec",
    b"\x8b\x44\x24", b"\x8b\x4c\x24", b"\x8b\x54\x24", b"\xa1", b"\x6a", b"\x68",
    b"\x33\xc0", b"\x8b\xc1", b"\xb8", b"\xd9", b"\x0f", b"\x64\xa1", b"\x8b\x0d",
    b"\x8b\x15", b"\x8b\x41", b"\x8b\x01", b"\xe9", b"\xff\x25", b"\xc2", b"\xc3",
    b"\x8a", b"\x66", b"\xf6", b"\x80", b"\x83\x3d", b"\x8d", b"\x52", b"\x50",
)


def main():
    xbe_path, funcs_path = sys.argv[1], sys.argv[2]
    data = open(xbe_path, "rb").read()
    u32 = lambda o: struct.unpack_from("<I", data, o)[0]
    base = u32(0x104)
    sections = []
    for i in range(u32(0x11C)):
        o = u32(0x120) - base + i * 0x38
        _, va, vsize, raw, rsize, name_addr = struct.unpack_from("<6I", data, o)
        name = data[name_addr - base:].split(b"\0", 1)[0].decode("latin-1")
        sections.append((name, va, vsize, raw, rsize))
    code = [(va, va + rsize, raw) for name, va, _, raw, rsize in sections if name in CODE_SECTIONS]

    def code_off(va):
        for lo, hi, raw in code:
            if lo <= va < hi:
                return raw + va - lo
        return None

    funcs = json.load(open(funcs_path))
    starts = sorted(int(f["start"], 16) for f in funcs)
    ends = {int(f["start"], 16): int(f["end"], 16) for f in funcs}
    known = set(starts)

    found = {}
    for name, va, _, raw, rsize in sections:
        if name.startswith("$$") or name == ".XTLID":
            continue
        for off in range(0, rsize - 3):
            v = u32(raw + off)
            if v in known or v in found:
                continue
            o = code_off(v)
            if o is None or o < 4:
                continue
            body = data[o:o + 8]
            if not body.startswith(ENTRY):
                continue
            prev = data[o - 1]
            aligned_ref = (va + off) % 4 == 0 and name not in CODE_SECTIONS
            # strong: entry follows padding/ret, or a 4-aligned data slot points at it
            if prev not in PAD and not (data[o - 3] == 0xC2):
                continue
            if not aligned_ref and name in CODE_SECTIONS:
                # immediates inside code: require a push/mov imm32 opcode before the dword
                if data[raw + off - 1] not in (0x68, 0xB8, 0xB9, 0xBA, 0xBB, 0xBE, 0xBF) and data[raw + off - 2] != 0xC7:
                    continue
            i = bisect.bisect_right(starts, v) - 1
            owner = starts[i] if i >= 0 else 0
            inside = owner and v < ends.get(owner, 0)
            found[v] = (name, va + off, owner if inside else 0, body.hex())

    for v in sorted(found):
        name, ref, owner, body = found[v]
        where = f"inside sub_{owner:08X}" if owner else "in a gap"
        print(f"0x{v:08X}  ref {name}@0x{ref:08X}  {where:24}  {body}")
    print(f"-- {len(found)} candidates ({sum(1 for f in found.values() if not f[2])} in gaps)")

    if "--write" in sys.argv:
        out = sys.argv[sys.argv.index("--write") + 1]
        seeds = [{"start": f"0x{v:08X}", "note": f"referenced from {found[v][0]} 0x{found[v][1]:08X}"}
                 for v in sorted(found) if not found[v][2]]
        json.dump(seeds, open(out, "w"), indent=1)
        print(f"wrote {len(seeds)} gap seeds to {out}")


if __name__ == "__main__":
    main()
