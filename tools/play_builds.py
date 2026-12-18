"""Pipelines built during play (after the first frames) per run, from debug_log_frame_timing: the coverage gaps
a run met. Usage: python tools/play_builds.py <run>..."""
import re, sys
for run in sys.argv[1:]:
    n = frames = worst = 0
    try:
        for l in open(f'work/runs/{run}.log', encoding='utf-8', errors='replace'):
            m = re.search(r'\[frame cpu\] (\d+) interval_us=(\d+) .*pipelines=(\d+)', l)
            if m and int(m.group(1)) > 10 and int(m.group(3)) > 0:
                n += int(m.group(3)); frames += 1; worst = max(worst, int(m.group(2)))
    except FileNotFoundError:
        continue
    print(f'{run}: {n} pipelines built in play, {frames} frames, worst {worst / 1000:.0f} ms')
