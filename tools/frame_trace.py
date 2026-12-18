import re,sys
lines=open('work/runs/ft1.log',encoding='utf-8',errors='replace').read().splitlines()
# find second swap
sw=[i for i,l in enumerate(lines) if '[swap] frame=' in l]
a,b=sw[1],sw[2]
print('frame lines',lines[a][60:],'->',lines[b][60:])
groups=[]
cur=None
i=a
while i<b:
    l=lines[i]
    if '[draw state] ' in l:
        m=re.search(r'vs=(\w+) ps=(\w+) prim=(\d+) idx=(\d+) \| SURFACE_INFO=(\w+) COLOR_INFO=(\w+),(\w+),(\w+),(\w+) DEPTH_INFO=(\w+) MODECONTROL=(\w+) COLOR_MASK=(\w+).*DEPTHCONTROL=(\w+)',l)
        vs,ps,prim,idx,si,c0,c1,c2,c3,di,mc,cm,dc=m.groups()
        vp=re.search(r'vport x ([-\d.]+)\+([-\d.]+) y ([-\d.]+)\+([-\d.]+)',lines[i+1])
        tex=lines[i+2].split('[draw tex]')[1] if '[draw tex]' in lines[i+2] else ''
        key=(si,c0,c1,c2,c3,di,mc,cm)
        if cur and cur['key']==key:
            cur['n']+=1; cur['ps'].add(ps); cur['last_tex']=tex
        else:
            cur={'key':key,'n':1,'ps':{ps},'vp':vp.groups() if vp else None,'first':i,'tex':tex,'last_tex':tex,'dc':dc}
            groups.append(cur)
    elif 'resolve in debug range' in l:
        groups.append({'res':l.split('resolve in debug range: ')[1]}); cur=None
    i+=1
for g in groups:
    if 'res' in g: print('   RESOLVE',g['res']); continue
    si,c0,c1,c2,c3,di,mc,cm=g['key']
    print(f"{g['n']:5d} draws SI={si} C0={c0} C1={c1} DI={di} MC={mc} CM={cm} DC={g['dc']} vp={g['vp']} ps#{len(g['ps'])} tex:{g['tex'][:150]}")
