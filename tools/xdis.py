import sys
from capstone import Cs, CS_ARCH_X86, CS_MODE_32
d = open(r'X:\game_files\Default.xbe','rb').read()
import struct
base = struct.unpack_from('<I', d, 0x104)[0]
nsec = struct.unpack_from('<I', d, 0x11C)[0]
sh = struct.unpack_from('<I', d, 0x120)[0] - base
def off(va):
    for i in range(nsec):
        fl, v, vs, raw, rs = struct.unpack_from('<5I', d, sh + i*56)
        if v <= va < v + rs: return raw + va - v
va = int(sys.argv[1], 16); n = int(sys.argv[2])
md = Cs(CS_ARCH_X86, CS_MODE_32)
for i in md.disasm(d[off(va):off(va)+n], va):
    print(f'{i.address:08X}  {i.mnemonic} {i.op_str}')
