# Run inside qrenderdoc. RD_IN, RD_OUT text file, RD_EVENTS: every pixel shader read-only descriptor with its
# resource, view format and texture type (also unused ones).
import os
import renderdoc as rd
inp = os.environ['RD_IN']; out = os.environ['RD_OUT']
log = open(out, 'w')
try:
    cap = rd.OpenCaptureFile(); cap.OpenFile(inp, '', None)
    st, ctl = cap.OpenCapture(rd.ReplayOptions(), None)
    if ctl is None:
        raise RuntimeError('OpenCapture: %s' % st)
    texs = {t.resourceId: t for t in ctl.GetTextures()}
    for eid in [int(x) for x in os.environ['RD_EVENTS'].split(',')]:
        ctl.SetFrameEvent(eid, True)
        ps = ctl.GetPipelineState()
        refl = ps.GetShaderReflection(rd.ShaderStage.Pixel)
        for u in ps.GetReadOnlyResources(rd.ShaderStage.Pixel, False):
            d = u.descriptor; a = u.access
            t = texs.get(d.resource)
            nm = refl.readOnlyResources[a.index].name if a.index < len(refl.readOnlyResources) else '?'
            log.write('%d %s res %s view %s fmt %s type %s tex %s mips %s firstMip %d numMips %d\n' % (
                eid, nm, d.resource, d.view, d.format.Name(), d.textureType,
                ('%dx%d %s' % (t.width, t.height, t.format.Name())) if t else None,
                t.mips if t else None, d.firstMip, d.numMips))
    ctl.Shutdown(); cap.Shutdown()
except Exception:
    import traceback; log.write(traceback.format_exc())
log.close(); os._exit(0)
