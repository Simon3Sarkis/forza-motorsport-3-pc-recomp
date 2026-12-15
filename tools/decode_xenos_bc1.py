"""Decode a raw Xenos tiled BC1 (k_DXT1) dump to PNG: decode_xenos_bc1.py in.bin width height pitch out.png
(endian 8in16, as the texture loads log reports for these textures)."""
import sys, struct
import numpy as np
from PIL import Image

def tiled_offset_2d(x, y, pitch, bpb_log2):
    pitch = (pitch + 31) & ~31
    macro = ((x >> 5) + (y >> 5) * (pitch >> 5)) << (bpb_log2 + 7)
    micro = ((x & 7) + ((y & 0xE) << 2)) << bpb_log2
    offset = macro + ((micro & ~0xF) << 1) + (micro & 0xF) + ((y & 1) << 4)
    return (((offset & ~0x1FF) << 3) + ((y & 16) << 7) + ((offset & 0x1C0) << 2) +
            (((((y & 8) >> 2) + (x >> 3)) & 3) << 6) + (offset & 0x3F))

def rgb565(c):
    return np.array([((c >> 11) & 31) * 255 // 31, ((c >> 5) & 63) * 255 // 63, (c & 31) * 255 // 31], float)

def main():
    path, w, h, pitch, out = sys.argv[1], int(sys.argv[2]), int(sys.argv[3]), int(sys.argv[4]), sys.argv[5]
    raw = bytearray(open(path, 'rb').read())
    raw[0::2], raw[1::2] = raw[1::2], raw[0::2]  # 8in16
    bw, bh, pb = w // 4, h // 4, pitch // 4
    img = np.zeros((h, w, 3), np.uint8)
    for by in range(bh):
        for bx in range(bw):
            o = tiled_offset_2d(bx, by, pb, 3)
            c0, c1, idx = struct.unpack_from('<HHI', raw, o)
            p0, p1 = rgb565(c0), rgb565(c1)
            pal = [p0, p1, (2 * p0 + p1) / 3, (p0 + 2 * p1) / 3] if c0 > c1 else [p0, p1, (p0 + p1) / 2, np.zeros(3)]
            for i in range(16):
                img[by * 4 + i // 4, bx * 4 + i % 4] = pal[(idx >> (2 * i)) & 3]
    Image.fromarray(img).save(out)

main()
