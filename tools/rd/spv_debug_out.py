"""Patch a pixel shader's SPIR-V disassembly so it outputs chosen values instead of its colour.
spv_debug_out.py in.spvasm out.spvasm AFTER_ID X Y Z W
Stores float4(X, Y, Z, W) (SPIR-V float ids written %123, or numbers) into a private variable right after the
instruction defining %AFTER_ID, and writes that variable to xe_out_fragment_data_0 at every store to it.
Used with tools/rd/shaderedit.py (RD_SPV) as a shader 'debugger' when RenderDoc's debugger is unavailable."""
import sys, re
src, dst, after = sys.argv[1], sys.argv[2], sys.argv[3]
comps = sys.argv[4:8]
lines = open(src).read().split('\n')
consts, values = [], []
for i, c in enumerate(comps):
    if not c.startswith('%'):
        consts.append('%%dbgc%d = OpConstant %%float %s' % (i, c)); values.append('%%dbgc%d' % i)
    else:
        values.append(c)
out = []
for l in lines:
    s = l.strip()
    if s.startswith('%main = OpFunction '):
        out += consts
        out += ['%_ptr_Private_v4float_dbg = OpTypePointer Private %v4float',
                '%dbgvar = OpVariable %_ptr_Private_v4float_dbg Private']
    if s.startswith('OpStore %xe_out_fragment_data_0 '):
        out.append('%dbgload' + str(len(out)) + ' = OpLoad %v4float %dbgvar')
        l = 'OpStore %xe_out_fragment_data_0 %dbgload' + str(len(out) - 1)
    out.append(l)
    if re.match(r'\s*%' + after + r' = ', l):
        out.append('%dbgvec = OpCompositeConstruct %v4float ' + ' '.join(values))
        out.append('OpStore %dbgvar %dbgvec')
open(dst, 'w').write('\n'.join(out))
