# Run inside qrenderdoc. RD_IN, RD_OUT (text), RD_EVENTS. Viewport, scissor, blend, post-VS positions,
# and the pixel shader's disassembly for each event.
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
def w(*a): log.write(' '.join(str(x) for x in a) + '\n')
try:
    cap = rd.OpenCaptureFile(); cap.OpenFile(inp, '', None)
    st, ctl = cap.OpenCapture(_replay_opts(), None)
    if ctl is None:
        raise RuntimeError('OpenCapture: %s' % st)
    for eid in events:
        ctl.SetFrameEvent(eid, True)
        ps = ctl.GetPipelineState()
        vk = ctl.GetVulkanPipelineState()
        w('=== event', eid)
        for v in vk.viewportScissor.viewportScissors:
            vp = v.vp; sc = v.scissor
            w('viewport', vp.x, vp.y, vp.width, vp.height, vp.minDepth, vp.maxDepth, 'scissor', sc.x, sc.y, sc.width, sc.height)
        for i, b in enumerate(vk.colorBlend.blends):
            w('blend', i, 'enabled', b.enabled, 'writeMask', b.writeMask, 'color', b.colorBlend.source, b.colorBlend.operation, b.colorBlend.destination)
        w('rasterizer cull', vk.rasterizer.cullMode, 'discard', vk.rasterizer.rasterizerDiscardEnable, 'depthClamp', vk.rasterizer.depthClampEnable, 'depthClip', vk.rasterizer.depthClipEnable)
        try:
            mesh = ctl.GetPostVSData(0, 0, getattr(rd.MeshDataStage, os.environ.get("RD_STAGE", "VSOut")))
            data = ctl.GetBufferData(mesh.vertexResourceId, mesh.vertexByteOffset, mesh.vertexByteStride * min(mesh.numIndices, 12))
            import struct
            for i in range(min(mesh.numIndices, 12)):
                vals = struct.unpack_from('%df' % (mesh.vertexByteStride // 4), data, i * mesh.vertexByteStride)
                w('vsout', i, [repr(x) for x in vals])
        except Exception as e:
            w('postvs failed', e)
        stage = getattr(rd.ShaderStage, os.environ.get('RD_SHADER', 'Pixel'))
        refl = ps.GetShaderReflection(stage)
        if refl:
            targets = ctl.GetDisassemblyTargets(True)
            dis = ctl.DisassembleShader(ps.GetGraphicsPipelineObject(), refl, targets[0])
            w('--- %s disassembly (%s)' % (stage, targets[0])); w(dis[:int(os.environ.get("RD_DIS_MAX", "12000"))])
            for i, cb in enumerate(refl.constantBlocks):
                try:
                    bind = ps.GetConstantBlock(stage, i, 0)
                    vars = ctl.GetCBufferVariableContents(ps.GetGraphicsPipelineObject(), refl.resourceId, stage,
                                                          ps.GetShaderEntryPoint(stage), i,
                                                          bind.descriptor.resource, bind.descriptor.byteOffset, bind.descriptor.byteSize)
                    def dump(vs, pre=''):
                        for v in vs:
                            if v.members: dump(v.members, pre + v.name + '.')
                            else: w('cb', i, pre + v.name, [round(v.value.f32v[k], 4) for k in range(v.columns * max(v.rows, 1))], [hex(v.value.u32v[k]) for k in range(v.columns * max(v.rows, 1))])
                    dump(vars)
                except Exception as e:
                    w('cb', i, 'failed', e)
    ctl.Shutdown(); cap.Shutdown()
except Exception:
    import traceback; log.write(traceback.format_exc())
log.close()
os._exit(0)
