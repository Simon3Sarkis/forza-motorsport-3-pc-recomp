# Run inside qrenderdoc. RD_IN = .rdc, RD_OUT = text file, RD_EVENTS = event ids.
# For each event: the pixel shader's sampled textures with size, format and min/max; PNGs next to RD_OUT.
import os
import renderdoc as rd
def _replay_opts():
    # RD_GPU=AMD|NVIDIA replays on that vendor's GPU (a capture taken on the AMD iGPU loses the device on NVIDIA).
    o = rd.ReplayOptions()
    v = os.environ.get('RD_GPU', '')
    if v:
        o.forceGPUVendor = getattr(rd.GPUVendor, 'AMD' if v.upper() == 'AMD' else 'nVidia')
    return o

inp = os.environ['RD_IN']; out = os.environ['RD_OUT']
events = [int(x) for x in os.environ['RD_EVENTS'].split(',') if x]
log = open(out, 'w')
try:
    cap = rd.OpenCaptureFile(); cap.OpenFile(inp, '', None)
    st, ctl = cap.OpenCapture(_replay_opts(), None)
    if ctl is None:
        raise RuntimeError('OpenCapture: %s' % st)
    texs = {t.resourceId: t for t in ctl.GetTextures()}
    names = {r.resourceId: r.name for r in ctl.GetResources()}
    for eid in events:
        ctl.SetFrameEvent(eid, True)
        ps = ctl.GetPipelineState()
        for stage in (rd.ShaderStage.Vertex, rd.ShaderStage.Pixel):
            try:
                used = ps.GetReadOnlyResources(stage, True)
                ids = [u.descriptor.resource for u in used]
            except Exception as e:
                log.write('api: %s\n' % e); ids = []
            for i, rid in enumerate(ids):
                t = texs.get(rid)
                if not t: continue
                mn, mx = ctl.GetMinMax(rid, rd.Subresource(0, 0, 0), rd.CompType.Typeless)
                log.write('%d %s tex%d %s %dx%d mips%d %s min=%s max=%s\n' % (eid, str(stage), i, names.get(rid, rid),
                          t.width, t.height, t.mips, t.format.Name(), [round(v, 4) for v in mn.floatValue],
                          [round(v, 4) for v in mx.floatValue]))
                s = rd.TextureSave(); s.resourceId = rid; s.destType = rd.FileType.PNG
                s.alpha = rd.AlphaMapping.Discard; s.comp.blackPoint = 0.0; s.comp.whitePoint = 1.0
                ctl.SaveTexture(s, out + '.e%d_%d.png' % (eid, i))
        sh = ps.GetShaderReflection(rd.ShaderStage.Pixel)
        log.write('%d ps %s\n' % (eid, sh.resourceId if sh else None))
    ctl.Shutdown(); cap.Shutdown()
except Exception:
    import traceback; log.write(traceback.format_exc())
log.close()
os._exit(0)
