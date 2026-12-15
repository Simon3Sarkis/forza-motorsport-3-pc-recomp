# Run inside qrenderdoc. RD_IN capture, RD_EVENT, RD_TEX (resource id number), RD_OUT png path,
# RD_PIX "x,y;x,y" pixels to print (written to RD_OUT + .txt).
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
log = open(out + '.txt', 'w')
try:
    cap = rd.OpenCaptureFile(); cap.OpenFile(inp, '', None)
    st, ctl = cap.OpenCapture(_replay_opts(), None)
    if ctl is None:
        raise RuntimeError('OpenCapture: %s' % st)
    
    want = int(os.environ['RD_TEX'])
    tex = None
    for t in ctl.GetTextures():
        if int(t.resourceId) == want: tex = t
    if tex is None:
        log.write('no texture %d\n' % want)
    else:
        pass
    for ev in os.environ['RD_EVENT'].split(','):
        ctl.SetFrameEvent(int(ev), True)
        log.write('event %s\n' % ev)
        if tex is None: break
        s = rd.TextureSave(); s.resourceId = tex.resourceId; s.destType = rd.FileType.PNG
        s.alpha = rd.AlphaMapping.Discard
        if tex.msSamp > 1:
            s.sample.sampleIndex = 0
        ok = ctl.SaveTexture(s, out.replace('.png', '_%s.png' % ev))
        log.write('save %s (%dx%d samples %d)\n' % (ok, tex.width, tex.height, tex.msSamp))
        for p in os.environ.get('RD_PIX', '').split(';'):
            if not p: continue
            x, y = [int(v) for v in p.split(',')]
            for smp in range(max(1, tex.msSamp)):
                v = ctl.PickPixel(tex.resourceId, x, y, rd.Subresource(0, 0, smp), rd.CompType.Typeless)
                log.write('%d,%d s%d %s\n' % (x, y, smp, [round(f, 4) for f in v.floatValue]))
    ctl.Shutdown(); cap.Shutdown()
except Exception:
    import traceback; log.write(traceback.format_exc())
log.close(); os._exit(0)
