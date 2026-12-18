"""Show the PowerPC listing around lines of generated code, with the function they belong to.
gen_ctx.py <generated cpp> <line> [before] [after]
gen_ctx.py <generated dir> sub_XXXXXXXX            (whole function)"""
import glob, os, re, sys

FUNC = re.compile(r'(?:DEFINE_REX_FUNC|PPC_FUNC_IMPL)\((?:__imp__)?(sub_[0-9A-F]{8}|rexcrt_\w+)\)')


def listing(lines, lo, hi):
    out = []
    for i in range(lo, hi):
        s = lines[i].strip()
        if s.startswith('// ') or s.startswith('loc_'):
            out.append(f'{i + 1:6}  {s}')
    return out


a = sys.argv[1]
if os.path.isdir(a):
    name = sys.argv[2]
    for f in glob.glob(os.path.join(a, '*_recomp.*.cpp')):
        lines = open(f, encoding='utf-8', errors='replace').readlines()
        for i, l in enumerate(lines):
            m = FUNC.search(l)
            if m and m.group(1) == name:
                j = i + 1
                while j < len(lines) and not lines[j].startswith('}'):
                    j += 1
                print(f'{os.path.basename(f)}:{i + 1} {name}')
                print('\n'.join(listing(lines, i, j)))
                sys.exit(0)
    sys.exit(f'{name} not found')

lines = open(a, encoding='utf-8', errors='replace').readlines()
n = int(sys.argv[2]) - 1
before = int(sys.argv[3]) if len(sys.argv) > 3 else 40
after = int(sys.argv[4]) if len(sys.argv) > 4 else 40
fn = '?'
for i in range(n, -1, -1):
    m = FUNC.search(lines[i])
    if m:
        fn = m.group(1); break
print(f'in {fn}')
print('\n'.join(listing(lines, max(0, n - before), min(len(lines), n + after))))
