# Run inside qrenderdoc. RD_IN, RD_OUT (folder), RD_TEX, RD_EVENTS: for each event, replay to it twice
# (via event 1 in between) and save the texture each time as <event>_a.png / <event>_b.png.
import os
import renderdoc as rd
def _replay_opts():
    # RD_GPU=AMD|NVIDIA replays on that vendor's GPU (a capture taken on the AMD iGPU loses the device on NVIDIA).
    o = rd.ReplayOptions()
    v = os.environ.get('RD_GPU', '')
    if v:
        o.forceGPUVendor = getattr(rd.GPUVendor, 'AMD' if v.upper() == 'AMD' else 'nVidia')
    return o
inp = os.environ['RD_IN']; out = os.environ['RD_OUT']; want = int(os.environ['RD_TEX'])
os.makedirs(out, exist_ok=True)
log = open(os.path.join(out, 'repro.txt'), 'w')
try:
    cap = rd.OpenCaptureFile(); cap.OpenFile(inp, '', None)
    st, ctl = cap.OpenCapture(_replay_opts(), None)
    if ctl is None:
        raise RuntimeError('OpenCapture: %s' % st)
    tex = [t for t in ctl.GetTextures() if int(t.resourceId) == want][0]
    for ev in [int(e) for e in os.environ['RD_EVENTS'].split(',')]:
        for tag in 'ab':
            ctl.SetFrameEvent(1, True)
            ctl.SetFrameEvent(ev, True)
            s = rd.TextureSave(); s.resourceId = tex.resourceId; s.destType = rd.FileType.PNG
            s.alpha = rd.AlphaMapping.Discard
            ctl.SaveTexture(s, os.path.join(out, '%d_%s.png' % (ev, tag)))
        log.write('%d done\n' % ev)
    ctl.Shutdown(); cap.Shutdown()
except Exception:
    import traceback; log.write(traceback.format_exc())
log.close(); os._exit(0)
