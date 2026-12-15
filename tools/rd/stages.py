# Run inside qrenderdoc. RD_IN = .rdc, RD_OUT = folder, RD_EVENTS = comma-separated event ids.
# For each event: the min/max of each colour output, and a PNG of it (0..1 range) in RD_OUT.
import os
import renderdoc as rd
def _replay_opts():
    # RD_GPU=AMD|NVIDIA replays on that vendor's GPU (a capture taken on the AMD iGPU loses the device on NVIDIA).
    o = rd.ReplayOptions()
    v = os.environ.get('RD_GPU', '')
    if v:
        o.forceGPUVendor = getattr(rd.GPUVendor, 'AMD' if v.upper() == 'AMD' else 'nVidia')
    return o

inp = os.environ['RD_IN']; outdir = os.environ['RD_OUT']
events = [int(x) for x in os.environ['RD_EVENTS'].split(',') if x]
os.makedirs(outdir, exist_ok=True)
log = open(os.path.join(outdir, 'stages.txt'), 'w')
try:
    cap = rd.OpenCaptureFile(); cap.OpenFile(inp, '', None)
    st, ctl = cap.OpenCapture(_replay_opts(), None)
    if ctl is None:
        raise RuntimeError('OpenCapture: %s' % st)
    texs = {t.resourceId: t for t in ctl.GetTextures()}
    def find(acts, eid):
        for a in acts:
            if a.eventId == eid: return a
            r = find(a.children, eid)
            if r: return r
    for eid in events:
        ctl.SetFrameEvent(eid, True)
        a = find(ctl.GetRootActions(), eid)
        outs = [o for o in a.outputs if o != rd.ResourceId.Null()] if a else []
        if a and a.depthOut != rd.ResourceId.Null(): outs.append(a.depthOut)
        for i, o in enumerate(outs):
            t = texs[o]
            sub = rd.Subresource(0, 0, 0)
            mn, mx = ctl.GetMinMax(o, sub, rd.CompType.Typeless)
            log.write('%d out%d %dx%d %s min=%s max=%s\n' % (eid, i, t.width, t.height, t.format.Name(),
                      [round(v, 4) for v in mn.floatValue], [round(v, 4) for v in mx.floatValue]))
            s = rd.TextureSave(); s.resourceId = o; s.destType = rd.FileType.PNG
            s.alpha = rd.AlphaMapping.Discard
            s.comp.blackPoint = 0.0; s.comp.whitePoint = 1.0
            ctl.SaveTexture(s, os.path.join(outdir, 'e%d_out%d.png' % (eid, i)))
    ctl.Shutdown(); cap.Shutdown()
except Exception:
    import traceback; log.write(traceback.format_exc())
log.close()
os._exit(0)
