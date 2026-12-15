# Run inside qrenderdoc. RD_IN, RD_OUT, RD_EVENT, RD_X, RD_Y: pixel history of the event's colour output 0
# at (x, y), up to that event, plus the depth/stencil state of the event.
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
x = int(os.environ['RD_X']); y = int(os.environ['RD_Y'])
log = open(out, 'w')
def w(*a): log.write(' '.join(str(v) for v in a) + '\n')
try:
    cap = rd.OpenCaptureFile(); cap.OpenFile(inp, '', None)
    st, ctl = cap.OpenCapture(_replay_opts(), None)
    if ctl is None:
        raise RuntimeError('OpenCapture: %s' % st)
    ctl.SetFrameEvent(eid, True)
    vk = ctl.GetVulkanPipelineState()
    ds = vk.depthStencil
    w('depth test', ds.depthTestEnable, 'write', ds.depthWriteEnable, 'func', ds.depthFunction,
      'stencil', ds.stencilTestEnable, 'front', ds.frontFace.function, ds.frontFace.reference, ds.frontFace.compareMask,
      'back', ds.backFace.function, ds.backFace.reference)
    def find(acts):
        for a in acts:
            if a.eventId == eid: return a
            r = find(a.children)
            if r: return r
    a = find(ctl.GetRootActions())
    tex = a.outputs[0]
    hist = ctl.PixelHistory(tex, x, y, rd.Subresource(0, 0, 0), rd.CompType.Typeless)
    for m in hist[-int(os.environ.get("RD_N", "12")):]:
        flags = [n for n in ('backfaceCulled', 'depthClipped', 'depthBoundsFailed', 'viewClipped', 'scissorClipped',
                             'shaderDiscarded', 'depthTestFailed', 'stencilTestFailed', 'sampleMasked', 'unboundPS',
                             'predicationSkipped') if getattr(m, n, False)]
        w(m.eventId, 'prim', m.primitiveID, 'pre', [round(v, 4) for v in m.preMod.col.floatValue],
          'shader', [round(v, 4) for v in m.shaderOut.col.floatValue], 'post', [round(v, 4) for v in m.postMod.col.floatValue],
          'depth', round(m.preMod.depth, 4), round(m.shaderOut.depth, 4), flags)
    ctl.Shutdown(); cap.Shutdown()
except Exception:
    import traceback; log.write(traceback.format_exc())
log.close(); os._exit(0)
