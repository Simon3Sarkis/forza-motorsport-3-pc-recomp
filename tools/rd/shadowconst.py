# Run inside qrenderdoc. RD_IN, RD_OUT (text), RD_MAX (draws to report, default 6).
# Finds draws whose pixel shader binds a 256x256 R16G16_UNORM texture at slot 11 (Forza 3's car shadow map)
# and writes their vertex shader float constants 13-18 (shadow lookup matrices) as floats.
import os, struct
import renderdoc as rd
inp = os.environ['RD_IN']; out = os.environ['RD_OUT']; mx = int(os.environ.get('RD_MAX', '6'))
log = open(out, 'w')
try:
    cap = rd.OpenCaptureFile(); cap.OpenFile(inp, '', None)
    st, ctl = cap.OpenCapture(rd.ReplayOptions(), None)
    texs = {t.resourceId: t for t in ctl.GetTextures()}
    def walk(acts):
        for a in acts:
            if a.children: yield from walk(a.children)
            elif a.flags & rd.ActionFlags.Drawcall: yield a
    found = 0
    for a in walk(ctl.GetRootActions()):
        ctl.SetFrameEvent(a.eventId, False)
        ps = ctl.GetPipelineState()
        refl = ps.GetShaderReflection(rd.ShaderStage.Pixel)
        if not refl: continue
        hit = False
        for u in ps.GetReadOnlyResources(rd.ShaderStage.Pixel, False):
            i = u.access.index
            nm = refl.readOnlyResources[i].name if i < len(refl.readOnlyResources) else ''
            t = texs.get(u.descriptor.resource)
            if nm == 'xe_texture11_2d_u' and t and t.width == 256 and t.height == 256 and 'R16G16_UNORM' in t.format.Name():
                hit = True
        if not hit: continue
        vrefl = ps.GetShaderReflection(rd.ShaderStage.Vertex)
        for i, cb in enumerate(vrefl.constantBlocks):
            if cb.name.find('float') < 0: continue
            b = ps.GetConstantBlock(rd.ShaderStage.Vertex, i, 0)
            vs = ctl.GetCBufferVariableContents(ps.GetGraphicsPipelineObject(), vrefl.resourceId, rd.ShaderStage.Vertex,
                                                ps.GetShaderEntryPoint(rd.ShaderStage.Vertex), i,
                                                b.descriptor.resource, b.descriptor.byteOffset, b.descriptor.byteSize)
            arr = vs[0].members if vs and vs[0].members else vs
            for k in range(13, 19):
                if k < len(arr):
                    log.write('%d c%d %s\n' % (a.eventId, k, ' '.join('%.6g' % arr[k].value.f32v[j] for j in range(4))))
        found += 1
        if found >= mx: break
    ctl.Shutdown(); cap.Shutdown()
except Exception:
    import traceback; log.write(traceback.format_exc())
log.close(); os._exit(0)
