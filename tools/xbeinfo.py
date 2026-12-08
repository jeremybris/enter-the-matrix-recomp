"""Dump the structure of an Xbox XBE: header, certificate, sections, libraries, kernel imports."""
import hashlib
import struct
import sys
import time

ENTRY_KEYS = {"retail": 0xA8FC57AB, "debug": 0x94859D4B}
THUNK_KEYS = {"retail": 0x5B6D40B6, "debug": 0xEFB1F152}


def main():
    data = open(sys.argv[1], "rb").read()
    if data[:4] != b"XBEH":
        raise SystemExit("not an XBE")
    u32 = lambda off: struct.unpack_from("<I", data, off)[0]
    base = u32(0x104)
    hdr_size, img_size = u32(0x108), u32(0x10C)

    sections = []
    nsec, sec_addr = u32(0x11C), u32(0x120)
    for i in range(nsec):
        o = sec_addr - base + i * 0x38
        flags, va, vsize, raw, rsize, name_addr = struct.unpack_from("<6I", data, o)
        name = data[name_addr - base:].split(b"\0", 1)[0].decode("latin-1")
        sections.append((name, va, vsize, raw, rsize, flags))

    def file_off(va):
        if va < base + hdr_size:
            return va - base
        for _, sva, vsize, raw, rsize, _ in sections:
            if sva <= va < sva + rsize:
                return raw + (va - sva)
        return None

    def in_image(va):
        return base <= va < base + img_size

    kind = next(k for k, key in ENTRY_KEYS.items() if in_image(u32(0x128) ^ key))
    entry = u32(0x128) ^ ENTRY_KEYS[kind]
    thunk = u32(0x158) ^ THUNK_KEYS[kind]

    cert = u32(0x118) - base
    title = data[cert + 0xC:cert + 0xC + 80].decode("utf-16-le").split("\0")[0]
    print(f"sha256        {hashlib.sha256(data).hexdigest()}")
    print(f"size          {len(data)}")
    print(f"build         {kind}, linked {time.strftime('%Y-%m-%d %H:%M:%S', time.gmtime(u32(0x114)))} UTC")
    print(f"title         {title!r}  id {u32(cert + 8):08X}  region {u32(cert + 0xA0):X}  version {u32(cert + 0xAC):X}")
    print(f"base          {base:08X}  image size {img_size:X}  headers {hdr_size:X}")
    print(f"entry         {entry:08X}")
    print(f"tls dir       {u32(0x12C):08X}")
    print(f"kernel thunks {thunk:08X}")
    for label, off in (("debug path", 0x14C), ("debug file", 0x150)):
        a = u32(off)
        if a:
            print(f"{label:13} {data[a - base:].split(bytes(1), 1)[0].decode('latin-1')}")

    print("\nsections (name, vaddr, vsize, raw, rawsize, flags)")
    for name, va, vsize, raw, rsize, flags in sections:
        bits = "".join(c for c, m in (("W", 1), ("P", 2), ("X", 4), ("I", 8)) if flags & m)
        print(f"  {name:12} {va:08X} {vsize:8X} {raw:8X} {rsize:8X} {bits}")

    print("\nlibraries")
    nlib, lib_addr = u32(0x160), u32(0x164)
    for i in range(nlib):
        o = lib_addr - base + i * 16
        name = data[o:o + 8].rstrip(b"\0").decode("latin-1")
        major, minor, build, flags = struct.unpack_from("<4H", data, o + 8)
        print(f"  {name:8} {major}.{minor}.{build}  qfe {flags & 0x1FFF}  approved {(flags >> 13) & 3}  debug {flags >> 15}")

    ordinals = []
    o = file_off(thunk)
    while True:
        v = u32(o)
        if not v:
            break
        ordinals.append(v & 0x7FFFFFFF)
        o += 4
    print(f"\nkernel imports ({len(ordinals)}): {' '.join(map(str, sorted(ordinals)))}")

    tls = file_off(u32(0x12C))
    if tls is not None:
        start, end, index, callbacks, zero_fill, _ = struct.unpack_from("<6I", data, tls)
        print(f"\ntls           data {start:08X}-{end:08X} index@{index:08X} callbacks@{callbacks:08X} zerofill {zero_fill:X}")


if __name__ == "__main__":
    main()
