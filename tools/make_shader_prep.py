"""Generate src/forza3_shader_prep.inc: what the game needs to build its shaders before the first frame.

The port keeps a shader cache (cache/shaders/shareable: 4D53084D.xsh = guest shaders,
4D53084D.<fbo|fsi>.vk.xpso = pipeline descriptions). At start the SDK builds every stored pipeline.
A new player starts with an empty cache, so each shader and pipeline is built the first time a scene
shows it. This tool reads the caches of test and play sessions and writes a recipe the game follows
at start (src/forza3_shader_prep.cpp):

- each shader: where its microcode is in the player's own game (the program image, a loose .fxobj
  effect file or an .fxobj inside one of the game's zips), the few words the game rewrites at run
  time (vertex fetch instructions, set from each model's vertex layout), and the hash the rebuilt
  microcode must have;
- each pipeline description whose shaders can all be rebuilt (render states and shader hashes).

No game files or microcode go into the output: the game reads them from the player's copy and checks
each rebuilt shader against its hash.

Inputs:
  <scan folder>  every .fxobj of the game, unpacked by tools/xmem/extract_fxobj.py (work/shader_scan; disc 2:
                 extract_fxobj.py <installed content>/0000000000000000 work/shader_scan/dlc)
  <image>        the game's program image from guest memory 0x82000000 (work/xex_image.bin)
  <caches>...    folders searched for 4D53084D.xsh / 4D53084D.*.vk.xpso
Usage: python tools/make_shader_prep.py work/shader_scan work/xex_image.bin work
"""
import glob
import os
import re
import struct
import sys

import numpy as np
import xxhash

TITLE = '4D53084D'
IMAGE_BASE = 0x82000000
PIPELINE_RECORD = 68  # PipelineStoredDescription: description hash (8) + PipelineDescription (60)
MAX_PATCHED_FRACTION = 0.25  # more rewritten words than this: not the same shader
MAX_PATCHED_FRACTION_BARE = 0.3  # bare image shaders found by their first 8 words (see below)


def containers(d):
    """Xbox 360 shader containers in a blob: (byte offset of microcode, type 0 vertex / 1 pixel, words)."""
    out = []
    for m in re.finditer(rb'\x10\x2a\x11[\x00\x01]', d):
        c = m.start()
        if c + 28 > len(d):
            continue
        flags, vsize, psize, _, _, _, so = struct.unpack('>7I', d[c:c + 28])
        if not (0x24 <= so < vsize < 0x100000) or c + vsize + psize > len(d) or c + so + 8 > len(d):
            continue
        po, size = struct.unpack('>2I', d[c + so:c + so + 8])
        if size == 0 or size % 4 or po + size > psize:
            continue
        o = c + vsize + po
        # 0x102A1101 = vertex, 0x102A1100 = pixel; the cache stores 0 = vertex, 1 = pixel.
        out.append((o, 0 if flags & 1 else 1, d[o:o + size]))
    return out


def main():
    if len(sys.argv) < 4:
        sys.exit(__doc__)
    scan, image_path, cache_dirs = sys.argv[1], sys.argv[2], sys.argv[3:]

    # Shaders and pipelines from every cache.
    shaders, xsh_header = {}, None
    pipelines, xpso_headers = {'fbo': {}, 'fsi': {}}, {}
    for src in cache_dirs:
        for path in glob.glob(os.path.join(src, '**', f'{TITLE}.xsh'), recursive=True):
            d = open(path, 'rb').read()
            if d[:4] != b'XESH':
                continue
            if xsh_header is None:
                xsh_header = d[:8]
            elif d[:8] != xsh_header:
                print(f'skipped {path}: other shader storage version')
                continue
            q = 8
            while q + 12 <= len(d):
                h, w = struct.unpack('<QI', d[q:q + 12])
                n = w & 0x7FFFFFFF
                if q + 12 + n * 4 > len(d):
                    break
                shaders[h] = (w >> 31, d[q + 12:q + 12 + n * 4])
                q += 12 + n * 4
        for path in glob.glob(os.path.join(src, '**', f'{TITLE}.*.vk.xpso'), recursive=True):
            kind = 'fsi' if '.fsi.' in os.path.basename(path) else 'fbo'
            d = open(path, 'rb').read()
            if d[:4] != b'XEPS':
                continue
            header = xpso_headers.setdefault(kind, d[:12])
            if d[:12] != header:
                print(f'skipped {path}: other pipeline storage version')
                continue
            for i in range(12, len(d) - PIPELINE_RECORD + 1, PIPELINE_RECORD):
                record = d[i:i + PIPELINE_RECORD]
                pipelines[kind][record[:8]] = record

    # Where shaders are: the program image, loose .fxobj files, .fxobj entries in zips.
    # source = (kind, game path, zip entry): kind 0 image, 1 loose file, 2 zip entry, 3 zip entry in an
    # installed disc 2 package (path = package name\\zip path).
    sources = [(0, '', '')]
    blobs = [open(image_path, 'rb').read()]
    for p in sorted(glob.glob(os.path.join(scan, '**', '*.fxobj'), recursive=True)):
        rel = os.path.relpath(p, scan).replace('\\', '/')
        parts = rel.split('/')
        z = next((i for i, s in enumerate(parts) if s.lower().endswith('.zip')), None)
        if parts[0] == 'dlc' and z is not None:
            # Disc 2 content: <package>/<zip path inside it>, read from the installed package.
            sources.append((3, '/'.join(parts[1:z + 1]), '/'.join(parts[z + 1:])))
        elif z is None:
            sources.append((1, rel, ''))
        else:
            sources.append((2, '/'.join(parts[:z + 1]), '/'.join(parts[z + 1:])))
        blobs.append(open(p, 'rb').read())
    by_shape = {}  # (type, dwords) -> [(source, byte offset, words)]
    for si, d in enumerate(blobs):
        for o, t, u in containers(d):
            by_shape.setdefault((t, len(u) // 4), []).append((si, o, u))

    # Candidate locations of each cached shader (fewest rewritten words first).
    candidates = {}
    for h, (t, ucode) in shaders.items():
        want = np.frombuffer(ucode, dtype='>u4')
        n = len(want)
        best, found = None, []
        for si, o, u in by_shape.get((t, n), []):
            diff = np.nonzero(np.frombuffer(u, dtype='>u4') != want)[0]
            if len(diff) > MAX_PATCHED_FRACTION * n:
                continue
            if best is None or len(diff) < best:
                best, found = len(diff), []
            if len(diff) == best:
                found.append((si, o, [(int(i), int(want[i])) for i in diff]))
        if not found:
            # Engine shaders kept as bare microcode in the program image (no container), used as is.
            o = blobs[0].find(ucode)
            if o >= 0 and o % 4 == 0:
                found = [(0, o, [])]
        if not found and n >= 12:
            # D3D's own shaders, written into the command stream (IM_LOAD_IMMEDIATE) from a copy in the image after
            # it rewrites the vertex fetches and exports for the draw: found by their first 8 words (the header and
            # first instructions, not rewritten). The pre-race depth pass's 27-word vertex shader has 7 rewritten
            # words (fetches 9-14, exports 21 and 23; 0x820D5E20), just over the containers' limit.
            o = blobs[0].find(ucode[:32])
            while o >= 0:
                if o % 4 == 0 and o + n * 4 <= len(blobs[0]):
                    diff = np.nonzero(np.frombuffer(blobs[0][o:o + n * 4], dtype='>u4') != want)[0]
                    if len(diff) <= MAX_PATCHED_FRACTION_BARE * n and (not found or len(diff) < len(found[0][2])):
                        found = [(0, o, [(int(i), int(want[i])) for i in diff])]
                o = blobs[0].find(ucode[:32], o + 1)
        if found:
            candidates[h] = found

    # Read as few files as possible: the image (in memory already), then loose files, then the
    # zips covering the most remaining shaders.
    chosen = {}
    for h, found in candidates.items():
        pick = min(found, key=lambda f: sources[f[0]][0])
        if sources[pick[0]][0] < 2:
            chosen[h] = pick
    left = {h: f for h, f in candidates.items() if h not in chosen}
    while left:
        cover = {}
        for h, found in left.items():
            for f in found:
                cover.setdefault(sources[f[0]][1], set()).add(h)
        zip_path = max(cover, key=lambda z: (len(cover[z]), z))
        for h in cover[zip_path]:
            chosen[h] = next(f for f in left[h] if sources[f[0]][1] == zip_path)
            del left[h]

    recipes = {}
    for h, (si, o, patches) in chosen.items():
        t, ucode = shaders[h]
        n = len(ucode) // 4
        rebuilt = bytearray(blobs[si][o:o + n * 4])
        for i, v in patches:
            rebuilt[i * 4:i * 4 + 4] = struct.pack('>I', v)
        assert xxhash.xxh3_64_intdigest(bytes(rebuilt)) == h
        recipes[h] = (t, si, o, n, patches)

    out_pipelines = {}
    for kind, records in pipelines.items():
        kept = []
        for record in records.values():
            vs, _, ps, _ = struct.unpack('<QQQQ', record[8:40])
            if vs in recipes and (ps == 0 or ps in recipes):
                kept.append(record)
        out_pipelines[kind] = sorted(kept)

    used = sorted({r[1] for r in recipes.values()})
    index = {si: i for i, si in enumerate(used)}

    def game_path(rel):
        return 'game:\\\\' + rel.replace('/', '\\\\')

    lines = [
        '// Generated by tools/make_shader_prep.py: do not edit. No game data: shader hashes, where each',
        '// shader is in the game, the words the game rewrites at run time, and pipeline descriptions',
        '// (render states). See src/forza3_shader_prep.cpp.',
        f'// {len(recipes)} of {len(shaders)} shaders, '
        + ', '.join(f'{k} {len(v)} of {len(pipelines[k])} pipelines' for k, v in out_pipelines.items())
        + f', {len({sources[s][1] for s in used if sources[s][0] >= 2})} zips read',
        '',
        f'constexpr uint32_t kPrepImageBase = 0x{IMAGE_BASE:08X};',
        'constexpr PrepSource kPrepSources[] = {',
    ]
    for si in used:
        kind, path, entry = sources[si]
        shown = path.replace('/', '\\\\') if kind == 3 else (game_path(path) if path else '')
        lines.append(f'    {{{kind}, "{shown}", "{entry}"}},')
    lines += ['};', '']
    patch_list = []
    lines.append('constexpr PrepShader kPrepShaders[] = {')
    for h, (t, si, o, n, patches) in sorted(recipes.items()):
        lines.append(f'    {{0x{h:016X}ull, {t}, {index[si]}, {o}, {n}, {len(patch_list)}, {len(patches)}}},')
        patch_list += patches
    lines += ['};', '', 'constexpr PrepPatch kPrepPatches[] = {']
    for i in range(0, len(patch_list), 6):
        lines.append('    ' + ' '.join(f'{{{w}, 0x{v:08X}}},' for w, v in patch_list[i:i + 6]))
    if not patch_list:
        lines.append('    {0, 0},')
    lines += ['};', '']

    def byte_array(name, data):
        lines.append(f'constexpr uint8_t {name}[] = {{')
        for i in range(0, len(data), 20):
            lines.append('    ' + ' '.join(f'0x{b:02X},' for b in data[i:i + 20]))
        lines.append('};')

    byte_array('kPrepXshHeader', xsh_header)
    for kind in ('fbo', 'fsi'):
        cap = kind.capitalize()
        byte_array(f'kPrepXpsoHeader{cap}', xpso_headers.get(kind, b'XEPS' + b'\0' * 8))
        byte_array(f'kPrepPipelines{cap}', b''.join(out_pipelines[kind]) or b'\0')
        lines.append(f'constexpr size_t kPrepPipelineCount{cap} = {len(out_pipelines[kind])};')
    out = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'src', 'forza3_shader_prep.inc')
    with open(out, 'w', newline='\n') as f:
        f.write('\n'.join(lines) + '\n')
    print(lines[3])
    missing = [h for h in shaders if h not in recipes]
    print(f'{len(missing)} cached shaders not found in the game files (made by the game while running):',
          ' '.join(f'{h:016X}/{"vp"[shaders[h][0]]}{len(shaders[h][1]) // 4}' for h in missing[:20]))


if __name__ == '__main__':
    main()
