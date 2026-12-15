# Run inside qrenderdoc. RD_IN, RD_OUT: every draw's event id, index count and instance count.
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
log = open(out, 'w')
try:
    cap = rd.OpenCaptureFile(); cap.OpenFile(inp, '', None)
    st, ctl = cap.OpenCapture(_replay_opts(), None)
    if ctl is None:
        raise RuntimeError('OpenCapture: %s' % st)
    def walk(acts):
        for a in acts:
            if a.flags & rd.ActionFlags.Drawcall:
                log.write('%d %d %d\n' % (a.eventId, a.numIndices, a.numInstances))
            walk(a.children)
    walk(ctl.GetRootActions())
    ctl.Shutdown(); cap.Shutdown()
except Exception:
    import traceback; log.write(traceback.format_exc())
log.close(); os._exit(0)
