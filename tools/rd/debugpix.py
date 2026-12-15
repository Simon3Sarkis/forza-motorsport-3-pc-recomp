# Run inside qrenderdoc. RD_IN, RD_OUT, RD_EVENT, RD_X, RD_Y: step the pixel shader of that event at (x, y)
# and write every variable change (name = value).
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
def val(v):
    n = v.columns * max(v.rows, 1)
    if v.type in (rd.VarType.Float, rd.VarType.Half, rd.VarType.Double):
        return [round(v.value.f32v[i], 5) for i in range(n)]
    return [hex(v.value.u32v[i]) for i in range(n)]
try:
    cap = rd.OpenCaptureFile(); cap.OpenFile(inp, '', None)
    st, ctl = cap.OpenCapture(_replay_opts(), None)
    if ctl is None:
        raise RuntimeError('OpenCapture: %s' % st)
    ctl.SetFrameEvent(eid, True)
    inputs = rd.DebugPixelInputs(); inputs.sample = 0; inputs.primitive = rd.ReplayController.NoPreference
    trace = ctl.DebugPixel(x, y, inputs)
    if trace.debugger is None:
        w('no debugger'); raise SystemExit
    steps = 0
    while True:
        states = ctl.ContinueDebug(trace.debugger)
        if not states: break
        for s in states:
            for c in s.changes:
                v = c.after
                if v.members:
                    for m in v.members: w(s.nextInstruction, v.name + '.' + m.name, val(m))
                else:
                    w(s.nextInstruction, v.name, val(v))
            steps += 1
        if steps > 20000: break
    ctl.FreeDebugger(trace.debugger)
    ctl.Shutdown(); cap.Shutdown()
except SystemExit:
    pass
except Exception:
    import traceback; log.write(traceback.format_exc())
log.close(); os._exit(0)
