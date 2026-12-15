# Patch the SDK's prebuilt Vulkan resolve compute shaders (SPIR-V word arrays in
# third_party/rexglue-sdk/src/graphics/shaders/vulkan_spirv/resolve_full_*_cs.h) so that
# resolves to 16-bit-per-component destinations (k_16, k_16_16, k_16_16_16_16) honour the
# destination number format (RB_COPY_DEST_INFO.copy_dest_number, bits 13:15 of the dest info
# push constant) instead of always packing unsigned normalized:
#   0 unsigned normalized  clamp(v, 0, 1) * 65535 + 0.5      (unchanged)
#   1 signed normalized    round(clamp(v, -1, 1) * 32767)
#   2 unsigned integer     round(clamp(v, 0, 65535))
#   3 signed integer       round(clamp(v, -32768, 32767))
# v already carries the exponent bias. FM3 resolves its car shadow height map (k_16_16 render
# target) to k_16_16 as a signed integer with bias +10 and reads it back as a signed integer
# texture with exp_adjust -15.
#
# The CPU side (draw_util, cvar resolve_16bpc_number_format) passes copy_dest_number = 0 when
# the switch is off, which takes the original path.
#
# Usage: python tools/patch_resolve_spirv.py [--check]   (needs work/spvbuild/tools/spirv-*.exe)
import os, re, struct, subprocess, sys, tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SHADERS = os.path.join(ROOT, 'third_party', 'rexglue-sdk', 'src', 'graphics', 'shaders',
                       'vulkan_spirv')
TOOLS = os.path.join(ROOT, 'work', 'spvbuild', 'tools')
MARKER = '// Patched by tools/patch_resolve_spirv.py: 16-bit destination number format.'
FILES = ['resolve_full_16bpp_cs.h', 'resolve_full_16bpp_scaled_cs.h',
         'resolve_full_32bpp_cs.h', 'resolve_full_32bpp_scaled_cs.h',
         'resolve_full_64bpp_cs.h', 'resolve_full_64bpp_scaled_cs.h']


def tool(name, *args):
    r = subprocess.run([os.path.join(TOOLS, name + '.exe')] + list(args), capture_output=True,
                       text=True)
    if r.returncode:
        raise RuntimeError('%s failed: %s %s' % (name, r.stdout, r.stderr))
    return r.stdout


def read_words(text):
    arr = text[text.index('[] = {'):]
    return [int(x, 16) for x in re.findall(r'0x([0-9A-Fa-f]{8})', arr)]


def patch_asm(asm):
    lines = asm.split('\n')
    glsl = re.search(r'^\s*(%\S+) = OpExtInstImport "GLSL\.std\.450"', asm, re.M).group(1)
    tname = {}
    for m in re.finditer(r'^\s*(%\S+) = OpType(Float 32|Int 32 0|Int 32 1|Bool)\s*$', asm, re.M):
        tname[{'Float 32': 'f', 'Int 32 0': 'u', 'Int 32 1': 'i', 'Bool': 'b'}[m.group(2)]] = \
            m.group(1)
    vec = {}
    for m in re.finditer(r'^\s*(%\S+) = OpTypeVector (%\S+) (\d)\s*$', asm, re.M):
        vec[(m.group(2), int(m.group(3)))] = m.group(1)
    # The dest info push constant word (index 2) is loaded in the entry block.
    m = re.search(r'^\s*(%\S+) = OpAccessChain %\S+ (%\S+) %int_2\s*\n\s*(%\S+) = OpLoad %uint \1',
                  asm, re.M)
    if not m:
        raise RuntimeError('dest info load not found')
    dest_info = m.group(3)
    pat = re.compile(
        r'^(\s*)(%\S+) = OpExtInst (%\S+) ' + re.escape(glsl) + r' FClamp (%\S+) (%\S+) (%\S+)\n'
        r'\s*(%\S+) = OpVectorTimesScalar \3 \2 %float_65535\n'
        r'\s*(%\S+) = OpFAdd \3 \7 (%\S+)\n'
        r'\s*(%\S+) = OpConvertFToU (%\S+) \8\n', re.M)
    new_types, new_consts = [], []
    def get_vec(comp, n):
        key = (tname[comp], n)
        if key not in vec:
            name = '%%fx16_v%d%s' % (n, comp)
            new_types.append('%s = OpTypeVector %s %d' % (name, tname[comp], n))
            vec[key] = name
        return vec[key]
    consts = {}
    def const(kind, value, n=1):
        key = (kind, value, n)
        if key in consts:
            return consts[key]
        base = '%%fx16_%s_%s' % (kind, str(value).replace('-', 'm').replace('.', '_'))
        if n == 1:
            name = base
            t = tname[kind]
            lit = repr(float(value)) if kind == 'f' else str(int(value))
            new_consts.append('%s = OpConstant %s %s' % (name, t, lit))
        else:
            name = '%s_v%d' % (base, n)
            s = const(kind, value)
            new_consts.append('%s = OpConstantComposite %s %s' % (
                name, get_vec(kind, n), ' '.join([s] * n)))
        consts[key] = name
        return name
    count = [0]
    def repl(m):
        ind, a, ftype, x, lo, hi, b, c, half, d, utype = m.groups()
        n = next(k[1] for k, v in vec.items() if v == ftype)
        count[0] += 1
        p = '%%fx16_%d_' % count[0]
        o = [m.group(0).rstrip('\n').split('\n')[:3]]
        out = list(o[0])
        out.append('%s%su = OpConvertFToU %s %s' % (ind, p, utype, c))
        itype = get_vec('i', n)
        btype = get_vec('b', n)
        def rnd(src, lo_v, hi_v, scale=None):
            q = p + 'r%s_' % str(lo_v).replace('-', 'm')
            out.append('%s%sc = OpExtInst %s %s FClamp %s %s %s' % (
                ind, q, ftype, glsl, src, const('f', lo_v, n), const('f', hi_v, n)))
            v = q + 'c'
            if scale is not None:
                out.append('%s%sm = OpVectorTimesScalar %s %s %s' % (ind, q, ftype, v,
                                                                     const('f', scale)))
                v = q + 'm'
            out.append('%s%sr = OpExtInst %s %s RoundEven %s' % (ind, q, ftype, glsl, v))
            return q + 'r'
        sn = rnd(x, -1, 1, 32767)
        out.append('%s%ssni = OpConvertFToS %s %s' % (ind, p, itype, sn))
        out.append('%s%ssn = OpBitcast %s %ssni' % (ind, p, utype, p))
        ui = rnd(x, 0, 65535)
        out.append('%s%sui = OpConvertFToU %s %s' % (ind, p, utype, ui))
        si = rnd(x, -32768, 32767)
        out.append('%s%ssii = OpConvertFToS %s %s' % (ind, p, itype, si))
        out.append('%s%ssi = OpBitcast %s %ssii' % (ind, p, utype, p))
        out.append('%s%snum_s = OpShiftRightLogical %s %s %s' % (ind, p, tname['u'], dest_info,
                                                                const('u', 13)))
        out.append('%s%snum = OpBitwiseAnd %s %snum_s %s' % (ind, p, tname['u'], p,
                                                             const('u', 7)))
        prev = p + 'u'
        for k, src in ((1, p + 'sn'), (2, p + 'ui'), (3, p + 'si')):
            out.append('%s%sis%d = OpIEqual %s %snum %s' % (ind, p, k, tname['b'], p,
                                                            const('u', k)))
            out.append('%s%sis%dv = OpCompositeConstruct %s %s' % (
                ind, p, k, btype, ' '.join(['%sis%d' % (p, k)] * n)))
            out.append('%s%ssel%d = OpSelect %s %sis%dv %s %s' % (ind, p, k, utype, p, k, src,
                                                                  prev))
            prev = '%ssel%d' % (p, k)
        out.append('%s%s = OpBitwiseAnd %s %s %s' % (ind, d, utype, prev, const('u', 65535, n)))
        return '\n'.join(out) + '\n'
    body = pat.sub(repl, asm)
    if not count[0]:
        return None, 0
    # Declarations go right before the first OpFunction.
    i = body.index(' = OpFunction ')
    i = body.rindex('\n', 0, i) + 1
    body = body[:i] + '\n'.join(new_types + new_consts) + '\n' + body[i:]
    return body, count[0]


def main():
    check = '--check' in sys.argv
    tmp = tempfile.mkdtemp(prefix='fx16_')
    for f in FILES:
        path = os.path.join(SHADERS, f)
        text = open(path, encoding='utf-8').read()
        if MARKER in text:
            print(f, 'already patched')
            continue
        words = read_words(text)
        spv = os.path.join(tmp, f + '.spv')
        open(spv, 'wb').write(struct.pack('<%dI' % len(words), *words))
        asm = tool('spirv-dis', spv, '--no-color')
        patched, n = patch_asm(asm)
        if not n:
            print(f, 'no 16-bit unorm pack found')
            continue
        asm_path = os.path.join(tmp, f + '.spvasm')
        open(asm_path, 'w', newline='\n').write(patched)
        out_spv = os.path.join(tmp, f + '.out.spv')
        tool('spirv-as', asm_path, '-o', out_spv, '--target-env', 'spv1.0')
        tool('spirv-val', out_spv, '--target-env', 'vulkan1.0')
        new_words = struct.unpack('<%dI' % (os.path.getsize(out_spv) // 4),
                                  open(out_spv, 'rb').read())
        print(f, '%d pack sites, %d -> %d words, valid' % (n, len(words), len(new_words)))
        if check:
            continue
        name = re.search(r'const uint32_t (\w+)\[\]', text).group(1)
        rows = []
        for i in range(0, len(new_words), 8):
            rows.append('    ' + ', '.join('0x%08X' % w for w in new_words[i:i + 8]) + ',')
        dis = tool('spirv-dis', out_spv, '--no-color')
        out = (MARKER + '\n// Generated with `xb buildshaders`, then patched.\n#if 0\n' + dis +
               '#endif\n\nconst uint32_t %s[] = {\n' % name + '\n'.join(rows) + '\n};\n')
        open(path, 'w', newline='\n').write(out)


if __name__ == '__main__':
    main()
