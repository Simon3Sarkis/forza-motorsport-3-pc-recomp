# Run inside qrenderdoc: qrenderdoc.exe --python tools/rd/summary.py
# Reads RD_IN (a .rdc) and writes RD_OUT (text): every action with its event id, flags, outputs.
import os, sys
import renderdoc as rd
def _replay_opts():
    # RD_GPU=AMD|NVIDIA replays on that vendor's GPU (a capture taken on the AMD iGPU loses the device on NVIDIA).
    o = rd.ReplayOptions()
    v = os.environ.get('RD_GPU', '')
    if v:
        o.forceGPUVendor = getattr(rd.GPUVendor, 'AMD' if v.upper() == 'AMD' else 'nVidia')
    return o

inp = os.environ['RD_IN']; out = os.environ['RD_OUT']
f = open(out, 'w')
try:
    cap = rd.OpenCaptureFile()
    st = cap.OpenFile(inp, '', None)
    if st != rd.ResultCode.Succeeded:
        f.write('open failed %s\n' % st); raise SystemExit
    st, ctl = cap.OpenCapture(_replay_opts(), None)
    if ctl is None:
        raise RuntimeError('OpenCapture: %s' % st)
    if st != rd.ResultCode.Succeeded:
        f.write('replay failed %s\n' % st); raise SystemExit
    res = {r.resourceId: r.name for r in ctl.GetResources()}
    texs = {t.resourceId: t for t in ctl.GetTextures()}
    def walk(acts, depth):
        for a in acts:
            outs = [o for o in a.outputs if o != rd.ResourceId.Null()]
            od = ''
            for o in outs:
                t = texs.get(o)
                od += ' out=%s' % (res.get(o, str(o)))
                if t: od += '(%dx%d %s)' % (t.width, t.height, t.format.Name())
            f.write('%s%d %s [%s]%s\n' % ('  ' * depth, a.eventId, a.GetName(ctl.GetStructuredFile()), str(a.flags).replace('ActionFlags.', ''), od))
            walk(a.children, depth + 1)
    walk(ctl.GetRootActions(), 0)
    f.write('textures %d\n' % len(texs))
    ctl.Shutdown(); cap.Shutdown()
except SystemExit:
    pass
except Exception as e:
    import traceback; f.write(traceback.format_exc())
f.close()
os._exit(0)
