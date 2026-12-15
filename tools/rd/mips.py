# Run inside qrenderdoc. RD_IN, RD_OUT, RD_EVENT: for each texture the pixel shader reads at the event,
# per mip min/max, measured after two separate replays to the event.
import os
import renderdoc as rd
def _replay_opts():
    # RD_GPU=AMD|NVIDIA replays on that vendor's GPU (a capture taken on the AMD iGPU loses the device on NVIDIA).
    o = rd.ReplayOptions()
    v = os.environ.get('RD_GPU', '')
    if v:
        o.forceGPUVendor = getattr(rd.GPUVendor, 'AMD' if v.upper() == 'AMD' else 'nVidia')
    return o
inp = os.environ['RD_IN']; out = os.environ['RD_OUT']; eid = int(os.environ['RD_EVENT'])
log = open(out, 'w')
def w(*a): log.write(' '.join(str(v) for v in a) + '\n')
try:
    cap = rd.OpenCaptureFile(); cap.OpenFile(inp, '', None)
    st, ctl = cap.OpenCapture(_replay_opts(), None)
    if ctl is None:
        raise RuntimeError('OpenCapture: %s' % st)
    texs = {int(t.resourceId): t for t in ctl.GetTextures()}
    for rep in range(2):
        ctl.SetFrameEvent(1, True); ctl.SetFrameEvent(eid, True)
        ps = ctl.GetPipelineState()
        for b in ps.GetReadOnlyResources(rd.ShaderStage.Pixel, True):
            if True:
                rid = int(b.descriptor.resource)
                if rid not in texs: continue
                t = texs[rid]
                for m in range(t.mips):
                    for sl in range(t.arraysize):
                        mn, mx = ctl.GetMinMax(t.resourceId, rd.Subresource(m, sl, 0), rd.CompType.Typeless)
                        w('rep', rep, 'tex', rid, t.format.Name(), '%dx%d' % (t.width, t.height), 'mip', m, 'slice', sl,
                          [round(v, 4) for v in mn.floatValue], [round(v, 4) for v in mx.floatValue])
    ctl.Shutdown(); cap.Shutdown()
except Exception:
    import traceback; log.write(traceback.format_exc())
log.close(); os._exit(0)
