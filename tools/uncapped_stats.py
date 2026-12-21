"""Uncapped race numbers from debug_log_frame_timing logs: python tools/uncapped_stats.py <run>...
Per run, 'phase: race' to 'phase: end': FPS, frame time median / p99 / worst, the command thread's own CPU time a
frame and its waits (on the game: no_commands + wait_reg_mem; on the GPU: gpu_fence), swap and submit time, the GPU's
span, draws; then the main limit: the largest of game (the command thread waits for it), command thread, GPU."""
import re, statistics, sys
for run in sys.argv[1:]:
    on, cpu, gpu = False, [], []
    steps = []
    for l in open(f'work/runs/{run}.log', encoding='utf-8', errors='replace'):
        if 'phase: race' in l: on = True
        elif 'phase: end' in l: on = False
        elif on and '[frame cpu]' in l: cpu.append({k: int(v) for k, v in re.findall(r'(\w+)[= ](\d+)', l)})
        elif on and '[frame gpu]' in l:
            d = {k: int(v) for k, v in re.findall(r'(\w+)=(\d+)', l)}
            gpu.append(d.get('busy_us') or d['span_us'])
        elif on and 'time step' in l: steps.append(l.split('] ')[-1].strip())
    if not cpu: print(run, 'no race frames'); continue
    iv = sorted(d['interval_us'] / 1000 for d in cpu); n = len(iv)
    m = lambda k: statistics.mean(d.get(k, 0) for d in cpu) / 1000
    game, thread, g = m('no_commands_us') + m('wait_reg_mem_us'), m('thread_cpu_us'), statistics.mean(gpu) / 1000 if gpu else 0
    print(f'{run}: {n / sum(iv) * 1000:.1f} fps | frame {iv[n//2]:.2f} ms, p99 {iv[int(n*.99)]:.2f}, worst {iv[-1]:.1f} | '
          f'command thread {thread:.2f} ms (submit {m("submit_us"):.2f}, swap {m("swap_us"):.2f}), waits game {game:.2f}, '
          f'fence {m("gpu_fence_us"):.2f} | GPU {g:.2f} ms | draws {statistics.mean(d.get("draws", 0) for d in cpu):.0f}')
    for s in steps[:1] + steps[-1:]: print('   ', s)
