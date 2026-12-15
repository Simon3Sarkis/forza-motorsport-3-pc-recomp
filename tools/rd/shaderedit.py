# Run inside qrenderdoc. RD_IN capture, RD_OUT folder, RD_EVENT draw, RD_TEX texture to save, RD_N replays,
# RD_SPV optional SPIR-V file that replaces the draw's pixel shader for the whole replay.
# Writes orig.spv (the draw's pixel shader), <i>.png per replay, 0.raw (target texels) and shaderedit.txt.
import os
import renderdoc as rd
def _replay_opts():
    o = rd.ReplayOptions()
    v = os.environ.get('RD_GPU', '')
    if v:
        o.forceGPUVendor = getattr(rd.GPUVendor, 'AMD' if v.upper() == 'AMD' else 'nVidia')
    return o
inp = os.environ['RD_IN']; out = os.environ['RD_OUT']; ev = int(os.environ['RD_EVENT'])
want = int(os.environ['RD_TEX']); n = int(os.environ.get('RD_N', '3')); spv = os.environ.get('RD_SPV', '')
os.makedirs(out, exist_ok=True)
log = open(os.path.join(out, 'shaderedit.txt'), 'w')
try:
    cap = rd.OpenCaptureFile(); cap.OpenFile(inp, '', None)
    st, ctl = cap.OpenCapture(_replay_opts(), None)
    if ctl is None:
        raise RuntimeError('OpenCapture: %s' % st)
    ctl.SetFrameEvent(ev, True)
    ps = ctl.GetPipelineState()
    refl = ps.GetShaderReflection(rd.ShaderStage.Pixel)
    sid = ps.GetShader(rd.ShaderStage.Pixel)
    open(os.path.join(out, 'orig.spv'), 'wb').write(bytes(refl.rawBytes))
    log.write('shader %s encoding %s bytes %d\n' % (sid, refl.encoding, len(refl.rawBytes)))
    if spv:
        data = open(spv, 'rb').read()
        new, err = ctl.BuildTargetShader(refl.entryPoint, rd.ShaderEncoding.SPIRV, data,
                                         rd.ShaderCompileFlags(), rd.ShaderStage.Pixel)
        log.write('build %s err %s\n' % (new, err))
        ctl.ReplaceResource(sid, new)
    rt = ps.GetOutputTargets()[0].resource
    log.write('output target %s\n' % rt)
    tid = rt if want == 0 else [t.resourceId for t in ctl.GetTextures() if int(t.resourceId) == want][0]
    for i in range(n):
        ctl.SetFrameEvent(1, True)
        ctl.SetFrameEvent(ev, True)
        s = rd.TextureSave(); s.resourceId = tid; s.destType = rd.FileType.PNG
        s.alpha = rd.AlphaMapping.Discard
        ctl.SaveTexture(s, os.path.join(out, '%d.png' % i))
        if i == 0:  # raw texel data of the target at the event (e.g. RGBA16F), for exact debug values
            open(os.path.join(out, '0.raw'), 'wb').write(bytes(ctl.GetTextureData(tid, rd.Subresource(0, 0, 0))))
        log.write('replay %d saved\n' % i)
    ctl.Shutdown(); cap.Shutdown()
except Exception:
    import traceback; log.write(traceback.format_exc())
log.close(); os._exit(0)
