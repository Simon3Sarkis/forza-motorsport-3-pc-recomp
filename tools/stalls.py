"""Stalls over a length in a run log (forza3_debug_stall_ms): per thread, the sampled return addresses with
the function each lies in (generated/default/forza3_register.cpp). Usage: python tools/stalls.py <run> [min_ms=200]"""
import bisect, re, sys
name = sys.argv[1]
min_ms = float(sys.argv[2]) if len(sys.argv) > 2 else 200.0
funcs = sorted(int(a, 16) for a in re.findall(r'0x(8[0-9A-Fa-f]{7})', open('generated/default/forza3_register.cpp').read()))
def func_of(a):
    i = bisect.bisect_right(funcs, a) - 1
    return f'sub_{funcs[i]:08X}' if i >= 0 else '?'
show = False
for l in open(f'work/runs/{name}.log', encoding='utf-8', errors='replace'):
    m = re.search(r'\[stall\] ([\d.]+) ms without a frame', l)
    if m:
        show = float(m.group(1)) >= min_ms
        if show:
            print(l[l.index('[stall]'):].rstrip())
        continue
    m = re.search(r'\[stall\]   thread (\w+):(.*)', l)
    if m and show:
        parts = [p.split('x') for p in m.group(2).split()]
        if all(p[0] == '821E5A08' for p in parts) and '--all' not in sys.argv:
            continue  # waiting (the usual idle)
        print(f'  thread {m.group(1)}: ' + ' '.join(f'{a}({func_of(int(a, 16))})x{n}' for a, n in parts))
