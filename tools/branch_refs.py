"""List direct branches (b / bl, and conditional bc) to the given addresses: branch_refs.py <addr> [...]"""
import struct, sys
sys.path.insert(0, __import__('os').path.dirname(__file__))
from image import BASE, BIN, CODE_LO, CODE_HI
d = open(BIN, 'rb').read()
targets = {int(a, 16) for a in sys.argv[1:]}
for pc in range(CODE_LO, CODE_HI, 4):
    w = struct.unpack_from('>I', d, pc - BASE)[0]
    op = w >> 26
    if op == 18:
        off = w & 0x03FFFFFC
        if off & 0x02000000: off -= 0x04000000
        t = off if w & 2 else pc + off
        kind = 'bl' if w & 1 else 'b'
    elif op == 16:
        off = w & 0xFFFC
        if off & 0x8000: off -= 0x10000
        t = off if w & 2 else pc + off
        kind = 'bcl' if w & 1 else 'bc'
    else:
        continue
    if t in targets:
        print(f'{pc:08X} {kind:3} -> {t:08X}')
