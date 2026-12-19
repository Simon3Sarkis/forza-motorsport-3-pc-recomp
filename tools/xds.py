"""Forza 3 UI textures (.xds): a 52-byte header (the GPU fetch constant from byte 28) and the texels, Xenos tiled.
Only the 32-bit k_8_8_8_8 kind (button pictures). decode(data) -> (w, h, RGBA bytes); encode(w, h, rgba, header) ->
the same file layout with new texels.  python tools/xds.py IN.xds OUT.png  decodes one."""
import struct, sys

def fetch(data):
    return struct.unpack('>6I', data[28:52])

def info(data):
    d0, d1, d2 = fetch(data)[:3]
    fmt, endian = d1 & 63, (d1 >> 6) & 3
    w, h = (d2 & 0x1FFF) + 1, ((d2 >> 13) & 0x1FFF) + 1
    pitch = ((d0 >> 22) & 0x1FF) * 32
    tiled = bool(d0 >> 31)
    return fmt, endian, w, h, pitch, tiled

def _outer(y, width, lb):
    macro = ((y >> 5) * (width >> 5)) << (lb + 7)
    micro = ((y & 6) << 2) << lb
    return macro + ((micro & ~15) << 1) + (micro & 15) + ((y & 8) << (3 + lb)) + ((y & 1) << 4)

def _inner(x, y, lb, base):
    macro = (x >> 5) << (lb + 7)
    micro = (x & 7) << lb
    off = base + (macro + ((micro & ~15) << 1) + (micro & 15))
    return ((off & ~511) << 3) + ((off & 448) << 2) + (off & 63) + ((y & 16) << 7) + (((((y & 8) >> 2) + (x >> 3)) & 3) << 6)

def texel_offsets(w, h, pitch, tiled):
    lb = 2
    for y in range(h):
        row = _outer(y, pitch, lb) if tiled else 0
        for x in range(w):
            yield x, y, ((_inner(x, y, lb, row) >> lb) if tiled else (y * pitch + x)) * 4

def decode(data):
    fmt, endian, w, h, pitch, tiled = info(data)
    assert fmt == 6, 'not k_8_8_8_8: %d' % fmt
    t = data[52:]
    out = bytearray(w * h * 4)
    for x, y, o in texel_offsets(w, h, pitch, tiled):
        a, r, g, b = t[o:o + 4] if endian == 2 else t[o:o + 4][::-1]
        i = (y * w + x) * 4
        out[i:i + 4] = bytes((r, g, b, a))
    return w, h, bytes(out)

def encode(data, rgba):
    """data: the original file; rgba: w*h*4 bytes of the same size. Returns a new file."""
    fmt, endian, w, h, pitch, tiled = info(data)
    t = bytearray(data[52:])
    for x, y, o in texel_offsets(w, h, pitch, tiled):
        i = (y * w + x) * 4
        r, g, b, a = rgba[i:i + 4]
        px = bytes((a, r, g, b))
        t[o:o + 4] = px if endian == 2 else px[::-1]
    return data[:52] + bytes(t)

if __name__ == '__main__':
    from PIL import Image
    d = open(sys.argv[1], 'rb').read()
    print(info(d))
    w, h, px = decode(d)
    Image.frombytes('RGBA', (w, h), px).save(sys.argv[2])
