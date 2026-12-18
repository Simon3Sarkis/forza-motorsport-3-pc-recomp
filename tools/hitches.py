"""Frames over a limit in a run log with debug_log_frame_timing: each with its cause fields and the snap before it.
Usage: python tools/hitches.py <run name> [limit_ms=25]"""
import re, sys
name = sys.argv[1]
limit = float(sys.argv[2]) if len(sys.argv) > 2 else 25.0
last_snap = '-'
first = True
for l in open(f'work/runs/{name}.log', encoding='utf-8', errors='replace'):
    m = re.search(r'input_script: t=(\d+) ms .*snap (\w+)', l)
    if m:
        last_snap = m.group(2)
        continue
    m = re.search(r'\[frame cpu\] (\d+) (.*)', l)
    if not m:
        continue
    f = dict(kv.split('=') for kv in m.group(2).split() if '=' in kv)
    parts = re.search(r'\(replay (\d+) queue_lock (\d+) call (\d+)\)', m.group(2))
    if first:  # the first logged frame's interval runs from before the logging
        first = False
        continue
    iv = int(f['interval_us']) / 1000
    if iv > limit:
        print(f"after {last_snap:8s} frame {m.group(1):>6s} {iv:7.1f} ms  no_commands {int(f['no_commands_us'])/1000:6.1f}"
              f"  wait_reg_mem {int(f['wait_reg_mem_us'])/1000:6.1f}  gpu_fence {int(f['gpu_fence_us'])/1000:6.1f}"
              f"  submit {int(f['submit_us'])/1000:5.1f}  pipelines {f['pipelines']}  tex_loads {f['texture_loads']}"
              f"  upload_kb {f['upload_kb']}"
              + (f"  [replay {int(parts.group(1))/1000:.1f} lock {int(parts.group(2))/1000:.1f} call {int(parts.group(3))/1000:.1f}]"
                 if parts else ''))
