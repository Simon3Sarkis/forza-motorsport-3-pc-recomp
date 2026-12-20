"""Race numbers per run from debug_log_frame_timing logs (+ the monitor's .mon.txt): FPS, % of 1-s windows at
60 (>= 59 frames), the GPU command thread's CPU ms a frame, APU W. Window: 'phase: race' to 'phase: end'.
Usage: python tools/deck/race_stats.py <run>...  (work/runs/<run>.log)"""
import re, statistics, sys
from datetime import datetime
def ts(s): return datetime.strptime(s, '%H:%M:%S.%f')
for run in sys.argv[1:]:
    on, fr, a, b = False, [], None, None
    for l in open(f'work/runs/{run}.log', encoding='utf-8', errors='replace'):
        if 'phase: race' in l: on = True; a = ts(re.search(r'(\d\d:\d\d:\d\d\.\d+)\]', l)[1]); continue
        if 'phase: end' in l: on = False; b = ts(re.search(r'(\d\d:\d\d:\d\d\.\d+)\]', l)[1]); continue
        if on and '[frame cpu]' in l:
            t = ts(re.search(r'(\d\d:\d\d:\d\d\.\d+)\]', l)[1])
            d = {k: int(v) for k, v in re.findall(r'(\w+)=(\d+)', l)}
            fr.append((t, d))
    if not fr: print(run, 'no race frames'); continue
    dur = (fr[-1][0] - fr[0][0]).total_seconds()
    secs = {}
    for t, _ in fr: secs[int((t - fr[0][0]).total_seconds())] = secs.get(int((t - fr[0][0]).total_seconds()), 0) + 1
    full = [n for s, n in secs.items() if s < int(dur)]
    at60 = 100 * sum(n >= 59 for n in full) / max(1, len(full))
    cpu = statistics.mean(d['thread_cpu_us'] for _, d in fr) / 1000
    w = []
    try:
        for l in open(f'work/runs/{run}.mon.txt'):
            p = l.split()
            if p and p[0] == 't' and a and b and a <= ts(p[1]) < b: w.append(float(p[10]))
    except OSError: pass
    print(f'{run}: {len(fr)/dur:.1f} fps, {at60:.0f}% of seconds at 60, command thread {cpu:.1f} ms/frame, '
          f'p90 {sorted(d["thread_cpu_us"] for _, d in fr)[int(len(fr)*.9)]/1000:.1f}, '
          f'apu {statistics.mean(w) if w else 0:.1f} W, draws {statistics.mean(d["draws"] for _, d in fr):.0f}')
