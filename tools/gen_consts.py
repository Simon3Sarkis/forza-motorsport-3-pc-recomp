"""Constant stores in a generated function: tracks lis/addi/ori/li/mr per register (straight-line, no
branches followed) and prints each `stw rX,off(rBASE)` whose value is known, with the string at that
address when there is one. gen_consts.py <generated dir> sub_XXXXXXXX [base reg, default any]"""
import os, re, struct, subprocess, sys

sys.path.insert(0, os.path.dirname(__file__))
from image import BASE, BIN

data = open(BIN, 'rb').read()


def cstr(a):
    o = a - BASE
    if not 0 <= o < len(data):
        return None
    e = data.find(b'\0', o, o + 120)
    s = data[o:e] if e > o else b''
    return s.decode('latin1') if len(s) >= 3 and all(32 <= c < 127 for c in s) else None


gen, fn = sys.argv[1], sys.argv[2]
want = sys.argv[3] if len(sys.argv) > 3 else None
txt = subprocess.run([sys.executable, os.path.join(os.path.dirname(__file__), 'gen_ctx.py'), gen, fn],
                     capture_output=True, text=True).stdout
regs = {}
for line in txt.splitlines()[1:]:
    m = re.match(r'\s*\d+\s+// (\S+)\s*(.*)', line)
    if not m:
        continue
    op, args = m.group(1), [x.strip() for x in m.group(2).split(',')]
    def r(x): return int(x[1:]) if re.fullmatch(r'r\d+', x) else None
    try:
        if op == 'lis':
            regs[r(args[0])] = (int(args[1]) << 16) & 0xFFFFFFFF
        elif op == 'li':
            regs[r(args[0])] = int(args[1]) & 0xFFFFFFFF
        elif op == 'addi' and r(args[1]) in regs:
            regs[r(args[0])] = (regs[r(args[1])] + int(args[2])) & 0xFFFFFFFF
        elif op == 'ori' and r(args[1]) in regs:
            regs[r(args[0])] = regs[r(args[1])] | int(args[2])
        elif op == 'mr' and r(args[1]) in regs:
            regs[r(args[0])] = regs[r(args[1])]
        elif op in ('stw',):
            mm = re.match(r'(-?\d+)\((r\d+)\)', args[1])
            if mm and (want is None or mm.group(2) == want) and r(args[0]) in regs:
                v = regs[r(args[0])]
                print(f'{int(mm.group(1)):6} {mm.group(2)} = {v:08X} {cstr(v) or ""}')
        elif op == 'bl':
            for k in range(3, 13):
                regs.pop(k, None)
        elif args and r(args[0]) is not None and op not in ('stw', 'stb', 'sth', 'std', 'cmplwi', 'cmpwi', 'cmplw', 'cmpw'):
            regs.pop(r(args[0]), None)
    except ValueError:
        pass
