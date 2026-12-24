"""One line per deck_e21 race (from "phase: race" to "phase: end"): FPS, slowest 1 %, watts, clocks, late frames, the command thread, the busiest threads.
Usage: python tools/deck/race_table.py RUN...  (work/runs/RUN.log and .mon.txt)"""
import re,statistics as st,sys
from datetime import datetime
ts=lambda s: datetime.strptime(s,'%H:%M:%S.%f')
for r in sys.argv[1:]:
    a=b=None; fr=[]; on=False; err=built=0
    try: lines=open(f'work/runs/{r}.log',encoding='utf-8',errors='replace').readlines()
    except OSError: print(r,'no log'); continue
    for l in lines:
        m=re.search(r'(\d\d:\d\d:\d\d\.\d+)\].*phase: (race|end)',l)
        if m:
            on=m[2]=='race'
            if on: a=ts(m[1])
            else: b=ts(m[1])
        elif on and '[frame cpu]' in l: fr.append({k:int(v) for k,v in re.findall(r'(\w+)[= ](\d+)',l)})
        if '[error]' in l or '[critical]' in l: err+=1
    if not fr or not b: print(r,'race not finished'); continue
    w=[]; hz=[]; d={}; on=False
    try:
        for l in open(f'work/runs/{r}.mon.txt'):
            p=l.split()
            if p and p[0]=='t':
                on=a<=ts(p[1])<b
                if on: w.append(float(p[10])); hz.append(float(p[3]))
            elif on and len(p)==3: d.setdefault(p[2],[]).append(float(p[0].rstrip('%')))
    except OSError: pass
    iv=sorted(f['interval_us']/1000 for f in fr); n=len(iv); m=lambda k: st.mean(f.get(k,0) for f in fr)/1000
    top=sorted((sum(v)/max(1,len(w)) for v in d.values()),reverse=True)[:4]
    print(f'{r}: {n/sum(iv)*1000:.1f} fps, {st.mean(w) if w else 0:.2f} W, processor {st.mean(hz) if hz else 0:.0f} MHz | slowest 1 % {1000/st.mean(iv[-max(1,n//100):]):.1f} fps, median {iv[n//2]:.2f} p95 {iv[int(n*.95)]:.2f} p99 {iv[int(n*.99)]:.2f} worst {iv[-1]:.1f}, over18 {sum(x>18 for x in iv)}/{n} | '
          f'command thread {m("thread_cpu_us"):.2f} ms, submit {m("submit_us"):.2f}, replay {m("replay"):.2f} | draws {st.mean(f["draws"] for f in fr):.0f} | errors {err} | threads '+' '.join(f'{t:.0f}%' for t in top))
