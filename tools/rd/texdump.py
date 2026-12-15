# Run inside qrenderdoc. RD_IN, RD_OUT (folder), RD_EVENT, RD_TEXS (comma-separated resource ids):
# at the event, save each texture as PNG (mip 0) and as raw float data (.npy-like text summary).
import os, struct
import renderdoc as rd
inp = os.environ['RD_IN']; out = os.environ['RD_OUT']; ev = int(os.environ['RD_EVENT'])
want = [int(x) for x in os.environ['RD_TEXS'].split(',')]
os.makedirs(out, exist_ok=True)
log = open(os.path.join(out, 'texdump.txt'), 'w')
cap = rd.OpenCaptureFile(); cap.OpenFile(inp, '', None)
_, ctl = cap.OpenCapture(rd.ReplayOptions(), None)
ctl.SetFrameEvent(ev, True)
for t in ctl.GetTextures():
    rid = int(t.resourceId)
    if rid not in want: continue
    s = rd.TextureSave(); s.resourceId = t.resourceId; s.destType = rd.FileType.PNG; s.mip = 0
    s.alpha = rd.AlphaMapping.Discard
    ctl.SaveTexture(s, os.path.join(out, '%d.png' % rid))
    s.destType = rd.FileType.HDR
    ctl.SaveTexture(s, os.path.join(out, '%d.hdr' % rid))
    data = ctl.GetTextureData(t.resourceId, rd.Subresource(0, 0, 0))
    open(os.path.join(out, '%d.raw' % rid), 'wb').write(bytes(data))
    log.write('%d %dx%d %s bytes %d\n' % (rid, t.width, t.height, t.format.Name(), len(data)))
log.close(); ctl.Shutdown(); cap.Shutdown()
import sys; sys.exit(0)
