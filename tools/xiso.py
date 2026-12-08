"""Minimal XDVDFS (Xbox disc image) reader: list files or extract them.

usage: xiso.py list <iso>
       xiso.py extract <iso> <outdir> [name-substring ...]
"""
import os
import struct
import sys

SECTOR = 2048
MAGIC = b"MICROSOFT*XBOX*MEDIA"
# game partition offsets: plain xiso, redump full dump, and other known layouts
BASES = (0, 0x18300000, 0x0FD90000, 0x02080000)


def find_base(f):
    for base in BASES:
        f.seek(base + 32 * SECTOR)
        if f.read(20) == MAGIC:
            return base
    raise SystemExit("no XDVDFS volume descriptor found")


def walk(f, base, sector, size, prefix=""):
    """Yield (path, start_sector, size, is_dir) for every entry."""
    if size == 0:
        return
    f.seek(base + sector * SECTOR)
    table = f.read(size)
    stack = [0]
    seen = set()
    while stack:
        off = stack.pop()
        if off in seen or off + 14 > len(table):
            continue
        seen.add(off)
        left, right, start, fsize, attr, nlen = struct.unpack_from("<HHIIBB", table, off)
        if left == 0xFFFF:
            continue
        name = table[off + 14:off + 14 + nlen].decode("latin-1")
        if right:
            stack.append(right * 4)
        if left:
            stack.append(left * 4)
        path = prefix + name
        is_dir = bool(attr & 0x10)
        yield path, start, fsize, is_dir
        if is_dir:
            yield from walk(f, base, start, fsize, path + "/")


def entries(f):
    base = find_base(f)
    f.seek(base + 32 * SECTOR + 20)
    root_sector, root_size = struct.unpack("<II", f.read(8))
    return base, sorted(walk(f, base, root_sector, root_size))


def main():
    if len(sys.argv) < 3:
        raise SystemExit(__doc__)
    cmd, iso = sys.argv[1], sys.argv[2]
    with open(iso, "rb") as f:
        base, items = entries(f)
        if cmd == "list":
            total = 0
            for path, _, size, is_dir in items:
                if not is_dir:
                    total += size
                print(f"{'<DIR>' if is_dir else size:>12}  {path}")
            print(f"-- {sum(1 for i in items if not i[3])} files, {total} bytes, base 0x{base:X}")
            return
        out = sys.argv[3]
        filters = [s.lower() for s in sys.argv[4:]]
        for path, start, size, is_dir in items:
            if is_dir or (filters and not any(s in path.lower() for s in filters)):
                continue
            dest = os.path.join(out, *path.split("/"))
            os.makedirs(os.path.dirname(dest) or ".", exist_ok=True)
            f.seek(base + start * SECTOR)
            with open(dest, "wb") as o:
                left = size
                while left:
                    chunk = f.read(min(left, 1 << 22))
                    if not chunk:
                        raise SystemExit(f"short read in {path}")
                    o.write(chunk)
                    left -= len(chunk)
            print(f"extracted {path} ({size})")


if __name__ == "__main__":
    main()
