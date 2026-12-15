# Run inside qrenderdoc. RD_IN, RD_OUT, RD_EVENTS: which shader stages are bound, each stage's output
# signature, the tail of the pixel shader disassembly, and the vertex count / topology.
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
def w(*a): log.write(' '.join(str(v) for v in a) + '\n')
try:
    cap = rd.OpenCaptureFile(); cap.OpenFile(inp, '', None)
    st, ctl = cap.OpenCapture(_replay_opts(), None)
    if ctl is None:
        raise RuntimeError('OpenCapture: %s' % st)
    def find(acts, eid):
        for a in acts:
            if a.eventId == eid: return a
            r = find(a.children, eid)
            if r: return r
    for eid in events:
        ctl.SetFrameEvent(eid, True)
        ps = ctl.GetPipelineState()
        a = find(ctl.GetRootActions(), eid)
        w('=== event', eid, 'numIndices', a.numIndices, 'instances', a.numInstances, 'topology', ps.GetPrimitiveTopology())
        for stage in (rd.ShaderStage.Vertex, rd.ShaderStage.Geometry, rd.ShaderStage.Pixel):
            refl = ps.GetShaderReflection(stage)
            if not refl:
                w(stage, 'none'); continue
            w(stage, 'outputs', [(s.varName, s.regIndex, s.systemValue) for s in refl.outputSignature])
        refl = ps.GetShaderReflection(rd.ShaderStage.Vertex if os.environ.get("RD_VS") else rd.ShaderStage.Pixel)
        if refl:
            dis = ctl.DisassembleShader(ps.GetGraphicsPipelineObject(), refl, ctl.GetDisassemblyTargets(True)[0])
            w('--- ps tail'); w(dis if os.environ.get("RD_FULL") else dis[-6000:])
    ctl.Shutdown(); cap.Shutdown()
except Exception:
    import traceback; log.write(traceback.format_exc())
log.close(); os._exit(0)
