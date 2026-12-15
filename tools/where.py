"""For each address: the .pdata function containing it (or the ones around it) and its first instructions.
where.py <addr> [...] [-n N]"""
import bisect, struct, sys, os
sys.path.insert(0, os.path.dirname(__file__))
from image import *
import capstone
args = [a for a in sys.argv[1:] if not a.startswith('-n')]
n = int(next((a[2:] for a in sys.argv[1:] if a.startswith('-n')), 6))
d = open(BIN, 'rb').read()
ps = sorted((struct.unpack_from('>I', d, PDATA - BASE + i * 8)[0],
             ((struct.unpack_from('>I', d, PDATA - BASE + i * 8 + 4)[0] >> 8) & 0x3FFFFF) * 4) for i in range(PDATA_COUNT))
starts = [p[0] for p in ps]
md = capstone.Cs(capstone.CS_ARCH_PPC, capstone.CS_MODE_32 | capstone.CS_MODE_BIG_ENDIAN)
for a in args:
    a = int(a, 16)
    i = bisect.bisect_right(starts, a) - 1
    b, s = ps[i]
    inside = b <= a < b + s
    nb = ps[i + 1][0] if i + 1 < len(ps) else 0
    print(f"{a:08X}: " + (f"inside .pdata {b:08X}+{a - b:X} (size {s:X})" if inside else
          f"no .pdata; previous {b:08X}-{b + s:08X}, next {nb:08X}"))
    for ins in md.disasm(d[a - BASE:a - BASE + 4 * n], a):
        print(f"    {ins.address:08X}  {ins.mnemonic} {ins.op_str}")
