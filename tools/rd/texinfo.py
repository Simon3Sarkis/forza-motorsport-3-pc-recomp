# Run inside qrenderdoc. RD_IN, RD_OUT, RD_EVENT, RD_TEX (resource id number): the texture's samples/layers and,
# after that event, min/max of every sample and layer.
import os
import renderdoc as rd
def _replay_opts():
    # RD_GPU=AMD|NVIDIA replays on that vendor's GPU (a capture taken on the AMD iGPU loses the device on NVIDIA).
    o = rd.ReplayOptions()
    v = os.environ.get('RD_GPU', '')
    if v:
        o.forceGPUVendor = getattr(rd.GPUVendor, 'AMD' if v.upper() == 'AMD' else 'nVidia')
    return o
inp = os.environ['RD_IN']; out = os.environ['RD_OUT']; eid = int(os.environ['RD_EVENT']); tid = int(os.environ['RD_TEX'])
log = open(out, 'w')
def w(*a): log.write(' '.join(str(v) for v in a) + '\n')
try:
    cap = rd.OpenCaptureFile(); cap.OpenFile(inp, '', None)
    st, ctl = cap.OpenCapture(_replay_opts(), None)
    if ctl is None:
        raise RuntimeError('OpenCapture: %s' % st)
    ctl.SetFrameEvent(eid, True)
    for t in ctl.GetTextures():
        if int(t.resourceId) != tid: continue
        w('tex', tid, t.width, t.height, 'samples', t.msSamp, 'arraysize', t.arraysize, 'mips', t.mips, t.format.Name())
        for layer in range(t.arraysize):
            for s in range(max(t.msSamp, 1)):
                mn, mx = ctl.GetMinMax(t.resourceId, rd.Subresource(0, layer, s), rd.CompType.Typeless)
                w('layer', layer, 'sample', s, [round(v, 4) for v in mn.floatValue], [round(v, 4) for v in mx.floatValue])
    ctl.Shutdown(); cap.Shutdown()
except Exception:
    import traceback; log.write(traceback.format_exc())
log.close(); os._exit(0)
