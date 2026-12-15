# Run inside qrenderdoc. RD_IN, RD_OUT, RD_FROM, RD_TO: per draw in the event range, the viewport,
# scissor, depth target and vertex shader float constants 0-4 (a shadow/light matrix lives there).
import os
import renderdoc as rd
inp = os.environ['RD_IN']; out = os.environ['RD_OUT']
lo = int(os.environ.get('RD_FROM', '0')); hi = int(os.environ.get('RD_TO', '999999'))
log = open(out, 'w')
try:
    cap = rd.OpenCaptureFile(); cap.OpenFile(inp, '', None)
    st, ctl = cap.OpenCapture(rd.ReplayOptions(), None)
    def walk(acts):
        for a in acts:
            if a.children: yield from walk(a.children)
            elif a.flags & rd.ActionFlags.Drawcall: yield a
    for a in walk(ctl.GetRootActions()):
        if a.eventId < lo or a.eventId > hi: continue
        ctl.SetFrameEvent(a.eventId, False)
        ps = ctl.GetPipelineState()
        vp = ps.GetViewport(0); sc = ps.GetScissor(0)
        ds = ps.GetDepthTarget()
        line = '%d vp %g %g %g %g sc %d %d %d %d ds %s' % (a.eventId, vp.x, vp.y, vp.width, vp.height, sc.x, sc.y, sc.width, sc.height, ds.resource)
        if os.environ.get('RD_CONSTS'):
            vrefl = ps.GetShaderReflection(rd.ShaderStage.Vertex)
            for i, cb in enumerate(vrefl.constantBlocks):
                if cb.name.find('float') < 0: continue
                b = ps.GetConstantBlock(rd.ShaderStage.Vertex, i, 0)
                vs = ctl.GetCBufferVariableContents(ps.GetGraphicsPipelineObject(), vrefl.resourceId, rd.ShaderStage.Vertex,
                                                    ps.GetShaderEntryPoint(rd.ShaderStage.Vertex), i,
                                                    b.descriptor.resource, b.descriptor.byteOffset, b.descriptor.byteSize)
                arr = vs[0].members if vs and vs[0].members else vs
                for k in range(0, int(os.environ.get("RD_NCONST", "5"))):
                    if k < len(arr):
                        line += '\n  c%d %s' % (k, ' '.join('%.7g' % arr[k].value.f32v[j] for j in range(4)))
        log.write(line + '\n')
    ctl.Shutdown(); cap.Shutdown()
except Exception:
    import traceback; log.write(traceback.format_exc())
log.close(); os._exit(0)
