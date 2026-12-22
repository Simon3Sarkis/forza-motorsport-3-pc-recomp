"""Numbers per 'log phase: X' ... 'log phase: end' stretch of a run (debug_log_frame_timing logs + the monitor's .mon.txt):
FPS, the GPU command thread's CPU ms a frame, APU W. Usage: python tools/deck/phase_stats.py <run>  (work/runs/<run>.log)"""
import re, statistics, sys
from datetime import datetime
def ts(s): return datetime.strptime(s, '%H:%M:%S.%f')
run = sys.argv[1]
mon = []
try:
    for l in open(f'work/runs/{run}.mon.txt'):
        p = l.split()
        if p and p[0] == 't': mon.append((ts(p[1]), float(p[10])))
except OSError: pass
name, a, fr = None, None, []
for l in open(f'work/runs/{run}.log', encoding='utf-8', errors='replace'):
    m = re.search(r'(\d\d:\d\d:\d\d\.\d+)\]', l)
    if not m: continue
    t = ts(m[1])
    p = re.search(r'phase: (\w+)', l)
    if p and p[1] == 'end' and name and fr:
        s = (t - a).total_seconds()
        # A reading covers the 4 s before it, so the first one inside belongs partly to what was before.
        w = [x for u, x in mon if (u - a).total_seconds() > 4 and u <= t]
        cpu = [d for d in fr]
        print(f'{name:10} {s:5.1f} s  {len(fr)/s:5.1f} fps  command thread {statistics.mean(cpu)/1000:5.2f} ms  '
              f'apu {statistics.mean(w) if w else 0:5.2f} W ({len(w)} readings)')
        name = None
    elif p and p[1] != 'end': name, a, fr = p[1], t, []
    elif name and '[frame cpu]' in l: fr.append(int(re.search(r'thread_cpu_us=(\d+)', l)[1]))
