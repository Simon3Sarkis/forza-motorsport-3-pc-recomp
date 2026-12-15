# Run inside qrenderdoc. RD_IN, RD_OUT, RD_FROM, RD_TO: per draw in the event range, depth func/write,
# depth bias, blend, colour write mask, pixel shader id, index count.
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
lo = int(os.environ['RD_FROM']); hi = int(os.environ['RD_TO'])
log = open(out, 'w')
try:
    cap = rd.OpenCaptureFile(); cap.OpenFile(inp, '', None)
    st, ctl = cap.OpenCapture(_replay_opts(), None)
    if ctl is None:
        raise RuntimeError('OpenCapture: %s' % st)
    draws = []
    def walk(acts):
        for a in acts:
            if (a.flags & rd.ActionFlags.Drawcall) and lo <= a.eventId <= hi: draws.append(a)
            walk(a.children)
    walk(ctl.GetRootActions())
    for a in draws:
        ctl.SetFrameEvent(a.eventId, False)
        vk = ctl.GetVulkanPipelineState()
        ds = vk.depthStencil; r = vk.rasterizer
        b = vk.colorBlend.blends[0] if len(vk.colorBlend.blends) else None
        blend = 'none'
        if b is not None:
            blend = '%s %s/%s %s mask%x' % ('on' if b.enabled else 'off', str(b.colorBlend.source).split('.')[-1],
                str(b.colorBlend.destination).split('.')[-1], str(b.colorBlend.operation).split('.')[-1], b.writeMask)
        log.write('%d n%d z%s %s w%d bias c%.6g s%.6g clamp%.3g | %s | ps %s\n' % (
            a.eventId, a.numIndices, int(ds.depthTestEnable), str(ds.depthFunction).split('.')[-1], int(ds.depthWriteEnable),
            (r.depthBias if r.depthBiasEnable else 0.0), r.slopeScaledDepthBias, r.depthBiasClamp, blend,
            int(vk.fragmentShader.resourceId)))
    ctl.Shutdown(); cap.Shutdown()
except Exception:
    import traceback; log.write(traceback.format_exc())
log.close(); os._exit(0)
