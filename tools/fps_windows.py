import re,sys
T=r'\[\d+-\d+-\d+ (\d\d):(\d\d):(\d\d\.\d+)\]'
for n in sys.argv[1:]:
    L=open(f'work/runs/{n}.log',encoding='utf-8',errors='replace').read().splitlines()
    frames=[]; wall={}
    for l in L:
        m=re.search(T+r'.*\[frame cpu\] (\d+) interval_us=(\d+)',l)
        if m: frames.append((int(m.group(1))*3600+int(m.group(2))*60+float(m.group(3)), int(m.group(5))))
        m=re.search(T+r'.*input_script: t=\d+ ms .*snap (\w+)$',l)
        if m: wall[m.group(4)]=int(m.group(1))*3600+int(m.group(2))*60+float(m.group(3))
    ks=sorted(wall,key=wall.get)
    print(n)
    for a,b in zip(ks,ks[1:]):
        fr=[iv for t,iv in frames if wall[a]<=t<wall[b]]
        if fr: print('  %-6s-%-6s frames %4d fps %6.1f worst %6.1f ms  >25ms %d'%(a,b,len(fr),len(fr)/(wall[b]-wall[a]),max(fr)/1000,sum(1 for x in fr if x>25000)))
