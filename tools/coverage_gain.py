"""Pipelines each run's shader cache added beyond a base run's (the prepared list), and beyond all runs before
it: how fast coverage saturates. Usage: python tools/coverage_gain.py <base run> <run>..."""
import glob, os, sys
REC = 68
def records(run):
    out = set()
    for p in glob.glob(f'work/userdata/{run}/**/4D53084D.*.vk.xpso', recursive=True):
        d = open(p, 'rb').read()
        kind = 'fsi' if '.fsi.' in p else 'fbo'
        for i in range(12, len(d) - REC + 1, REC):
            out.add((kind, d[i:i + 8]))
    return out
base = records(sys.argv[1])
seen = set(base)
print(f'base {sys.argv[1]}: {len(base)} pipelines')
for run in sys.argv[2:]:
    r = records(run)
    if not r:
        print(f'{run}: no cache'); continue
    new_base = len(r - base); new_all = len(r - seen)
    seen |= r
    print(f'{run}: {len(r)} pipelines, {new_base} not prepared, {new_all} new to all runs before; total now {len(seen)}')
