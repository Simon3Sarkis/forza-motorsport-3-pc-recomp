"""Build the Windows exe icon from the game's own files: make_icon.py GAME_DIR OUT.ico [--png OUT.png]

Source: GAME_DIR/Media/UI/Textures.zip, entry UI4/Common/Forza_Logo3.xds - the red/grey Forza "F"
emblem the UI draws, 320x153 Xenos DXT5 (tiled, 8in16) with real alpha. The entry is stored with
zip method 21 (Xbox XMemCompress LZX), decoded here by a pure-Python port of libmspack's lzxd.
The emblem is cropped to its alpha bounds, centred on a transparent square with a little padding
(none at 32 px and below) and resized with LANCZOS (premultiplied alpha) to 16, 24, 32, 48, 64, 128 and 256 px. The .ico
holds 32-bit BGRA bitmaps for the small sizes and a PNG for 256. Needs Pillow and numpy.
"""
import io, os, struct, sys, zipfile
import numpy as np
from PIL import Image

ZIP_REL = os.path.join('Media', 'UI', 'Textures.zip')
ENTRY = 'UI4/Common/Forza_Logo3.xds'
SIZES = (256, 128, 64, 48, 32, 24, 16)
PAD = 1 / 32  # transparent margin per side, as a fraction of the icon size


class Fail(Exception):
    pass


# ---- LZX (port of libmspack lzxd.c: regular LZX, no reset interval, 32 KB frames) ----

POSITION_SLOTS = (30, 32, 34, 36, 38, 42, 50)
EXTRA_BITS = [0, 0, 0, 0] + [i // 2 - 1 for i in range(4, 36)] + [17] * 50
POSITION_BASE = [0]
for _i in range(1, 86):
    POSITION_BASE.append(POSITION_BASE[-1] + (1 << EXTRA_BITS[_i - 1]))


class Bits:
    def __init__(self, data):
        self.d, self.p, self.buf, self.left = data, 0, 0, 0

    def ensure(self, n):
        while self.left < n:
            w = self.d[self.p] | (self.d[self.p + 1] << 8) if self.p + 1 < len(self.d) else 0
            self.p += 2
            self.buf = ((self.buf << 16) | w) & ((1 << 64) - 1)
            self.left += 16

    def peek(self, n):
        return (self.buf >> (self.left - n)) & ((1 << n) - 1)

    def remove(self, n):
        self.left -= n

    def read(self, n):
        if n == 0:
            return 0
        self.ensure(n); v = self.peek(n); self.remove(n); return v

    def byte(self):
        if self.p >= len(self.d):
            raise Fail('LZX: input ended early')
        b = self.d[self.p]; self.p += 1; return b


def huff_table(lens):
    """Canonical MSB-first codes -> 16-bit lookup table of (symbol, length); None if empty."""
    table = [None] * 65536; code = 0; any_ = False
    for length in range(1, 17):
        for sym, l in enumerate(lens):
            if l == length:
                any_ = True
                start = code << (16 - length); end = start + (1 << (16 - length))
                if end > 65536:
                    raise Fail('LZX: bad Huffman table')
                table[start:end] = [(sym, length)] * (end - start)
                code += 1
        code <<= 1
    return table if any_ else None


def huff_sym(bits, table):
    bits.ensure(16)
    e = table[bits.peek(16)] if table else None
    if e is None:
        raise Fail('LZX: bad Huffman code')
    bits.remove(e[1]); return e[0]


def read_lens(bits, lens, first, last):
    pre = huff_table([bits.read(4) for _ in range(20)])
    x = first
    while x < last:
        z = huff_sym(bits, pre)
        if z == 17:
            y = bits.read(4) + 4; lens[x:x + y] = [0] * y; x += y
        elif z == 18:
            y = bits.read(5) + 20; lens[x:x + y] = [0] * y; x += y
        elif z == 19:
            y = bits.read(1) + 4; z = huff_sym(bits, pre)
            z = lens[x] - z
            if z < 0: z += 17
            lens[x:x + y] = [z] * y; x += y
        else:
            z = lens[x] - z
            if z < 0: z += 17
            lens[x] = z; x += 1


def lzx_decompress(data, out_len, window_bits=17):
    wsize = 1 << window_bits
    num_main = 256 + (POSITION_SLOTS[window_bits - 15] << 3)
    bits = Bits(data); window = bytearray(wsize); out = bytearray()
    main_len, len_len = [0] * (256 + 290 * 8), [0] * 250  # libmspack's MAXSYMBOLS sizes
    main_t = len_t = align_t = None
    R0 = R1 = R2 = 1
    pos = frame_posn = 0
    block_type = block_len = remaining = 0
    intel_size = 0
    if bits.read(1):
        intel_size = (bits.read(16) << 16) | bits.read(16)
    intel_started = False
    while len(out) < out_len:
        frame_size = min(32768, out_len - len(out))
        todo = frame_posn + frame_size - pos
        while todo > 0:
            if remaining == 0:
                if block_type == 3 and block_len & 1:
                    bits.p += 1
                block_type = bits.read(3)
                hi = bits.read(16); lo = bits.read(8)
                remaining = block_len = (hi << 8) | lo
                if block_type in (1, 2):
                    if block_type == 2:
                        align_t = huff_table([bits.read(3) for _ in range(8)])
                    read_lens(bits, main_len, 0, 256)
                    read_lens(bits, main_len, 256, num_main)
                    main_t = huff_table(main_len[:num_main])
                    if main_len[0xE8]:
                        intel_started = True
                    read_lens(bits, len_len, 0, 249)
                    len_t = huff_table(len_len[:249])
                elif block_type == 3:
                    intel_started = True
                    if bits.left == 0:
                        bits.ensure(16)
                    bits.left = 0; bits.buf = 0
                    R0, R1, R2 = struct.unpack('<III', bytes(bits.byte() for _ in range(12)))
                else:
                    raise Fail('LZX: bad block type %d' % block_type)
            run = min(remaining, todo)
            todo -= run; remaining -= run
            if block_type == 3:
                for _ in range(run):
                    window[pos] = bits.byte(); pos += 1
                run = 0
            while run > 0:
                m = huff_sym(bits, main_t)
                if m < 256:
                    window[pos] = m; pos += 1; run -= 1
                    continue
                m -= 256
                length = m & 7
                if length == 7:
                    if len_t is None:
                        raise Fail('LZX: empty length tree')
                    length += huff_sym(bits, len_t)
                length += 2
                slot = m >> 3
                if slot == 0:
                    off = R0
                elif slot == 1:
                    off = R1; R1 = R0; R0 = off
                elif slot == 2:
                    off = R2; R2 = R0; R0 = off
                else:
                    extra = EXTRA_BITS[slot]
                    off = POSITION_BASE[slot] - 2
                    if extra >= 3 and block_type == 2:
                        if extra > 3:
                            off += bits.read(extra - 3) << 3
                        off += huff_sym(bits, align_t)
                    elif extra:
                        off += bits.read(extra)
                    R2 = R1; R1 = R0; R0 = off
                if pos + length > wsize:
                    raise Fail('LZX: match past window end')
                src = pos - off
                for k in range(length):
                    window[pos + k] = window[(src + k) % wsize]
                pos += length; run -= length
            if run < 0:
                if -run > remaining:
                    raise Fail('LZX: match past block end')
                remaining += run
        if pos - frame_posn != frame_size:
            raise Fail('LZX: frame size mismatch')
        if bits.left > 0:
            bits.ensure(16)
        if bits.left & 15:
            bits.remove(bits.left & 15)
        frame = bytearray(window[frame_posn:frame_posn + frame_size])
        if intel_started and intel_size and frame_size > 10:
            cur = len(out); i = 0
            while i < frame_size - 10:
                if frame[i] != 0xE8:
                    i += 1; cur += 1; continue
                a = struct.unpack_from('<i', frame, i + 1)[0]
                if -cur <= a < intel_size:
                    struct.pack_into('<i', frame, i + 1, a - cur if a >= 0 else a + intel_size)
                i += 5; cur += 5
        out += frame
        frame_posn += frame_size
        if pos == wsize: pos = 0
        if frame_posn == wsize: frame_posn = 0
    return bytes(out)


def read_zip_entry(zpath, name):
    try:
        z = zipfile.ZipFile(zpath)
        info = z.getinfo(name)
    except (OSError, zipfile.BadZipFile) as e:
        raise Fail('cannot open %s: %s' % (zpath, e))
    except KeyError:
        raise Fail('%s has no entry %s' % (zpath, name))
    if info.compress_type != 21:
        return z.read(name)
    with open(zpath, 'rb') as f:
        f.seek(info.header_offset); h = f.read(30)
        nl, el = struct.unpack('<HH', h[26:30]); f.seek(info.header_offset + 30 + nl + el)
        comp = f.read(info.compress_size)
    # XMemCompress chunks: [FF, usize(BE16), csize(BE16)] or [csize(BE16)] (usize 0x8000), then LZX.
    p = 0; raw = bytearray()
    while p + 2 <= len(comp):
        if comp[p] == 0xFF:
            cs = struct.unpack('>H', comp[p + 3:p + 5])[0]; p += 5
        else:
            cs = struct.unpack('>H', comp[p:p + 2])[0]; p += 2
        if cs == 0:
            break
        raw += comp[p:p + cs]; p += cs
    return lzx_decompress(bytes(raw), info.file_size)


# ---- Xenos texture (.xds: 52-byte D3DTexture header + tiled data) ----

def tiled_offset(x, y, pitch, bpb_log2):
    pitch = (pitch + 31) & ~31
    macro = ((x >> 5) + (y >> 5) * (pitch >> 5)) << (bpb_log2 + 7)
    micro = ((x & 7) + ((y & 0xE) << 2)) << bpb_log2
    offset = macro + ((micro & ~0xF) << 1) + (micro & 0xF) + ((y & 1) << 4)
    return (((offset & ~0x1FF) << 3) + ((y & 16) << 7) + ((offset & 0x1C0) << 2) +
            (((((y & 8) >> 2) + (x >> 3)) & 3) << 6) + (offset & 0x3F))


def decode_xds_dxt5(d):
    if len(d) < 0x34 or struct.unpack_from('>I', d, 0)[0] != 3:
        raise Fail('%s: not a D3D texture' % ENTRY)
    w0, w1, w2 = struct.unpack_from('>III', d, 0x1C)
    fmt, endian = w1 & 63, (w1 >> 6) & 3
    w, h = (w2 & 0x1FFF) + 1, ((w2 >> 13) & 0x1FFF) + 1
    pitch = ((w0 >> 22) & 0x1FF) * 32
    if fmt != 20 or endian != 1 or not (w0 >> 31):
        raise Fail('%s: expected tiled DXT5 8in16, got format %d endian %d' % (ENTRY, fmt, endian))
    raw = bytearray(d[0x34:])
    raw[0::2], raw[1::2] = raw[1::2], raw[0::2]
    img = np.zeros((h, w, 4), np.uint8)
    for by in range((h + 3) // 4):
        for bx in range((w + 3) // 4):
            o = tiled_offset(bx, by, pitch // 4, 4)
            a0, a1 = raw[o], raw[o + 1]
            if a0 > a1:
                ap = [a0, a1] + [((7 - i) * a0 + i * a1) // 7 for i in range(1, 7)]
            else:
                ap = [a0, a1] + [((5 - i) * a0 + i * a1) // 5 for i in range(1, 5)] + [0, 255]
            ab = int.from_bytes(raw[o + 2:o + 8], 'little')
            c0, c1, idx = struct.unpack_from('<HHI', raw, o + 8)
            p0 = np.array([(c0 >> 11) * 255 // 31, ((c0 >> 5) & 63) * 255 // 63, (c0 & 31) * 255 // 31])
            p1 = np.array([(c1 >> 11) * 255 // 31, ((c1 >> 5) & 63) * 255 // 63, (c1 & 31) * 255 // 31])
            pal = [p0, p1, (2 * p0 + p1) // 3, (p0 + 2 * p1) // 3]
            for i in range(16):
                y, x = by * 4 + i // 4, bx * 4 + i % 4
                if y < h and x < w:
                    img[y, x, :3] = pal[(idx >> (2 * i)) & 3]
                    img[y, x, 3] = ap[(ab >> (3 * i)) & 7]
    return Image.fromarray(img, 'RGBA')


# ---- icon ----

def icon_images(logo):
    bbox = logo.getchannel('A').point(lambda a: 255 if a > 0 else 0).getbbox()
    logo = logo.crop(bbox)
    side = max(logo.size)
    canvas = Image.new('RGBA', (side, side), (0, 0, 0, 0))
    canvas.paste(logo, ((side - logo.width) // 2, (side - logo.height) // 2))
    src = canvas.convert('RGBa')
    out = {}
    for s in SIZES:
        inner = s if s <= 32 else round(s * (1 - 2 * PAD))  # no margin where every pixel counts
        im = src.resize((inner, inner), Image.LANCZOS).convert('RGBA')
        frame = Image.new('RGBA', (s, s), (0, 0, 0, 0))
        frame.paste(im, ((s - inner) // 2, (s - inner) // 2))
        out[s] = frame
    return out


def write_ico(images, path):
    blobs = []
    for s in SIZES:
        im = images[s]
        if s >= 256:
            b = io.BytesIO(); im.save(b, 'PNG', optimize=True); blobs.append(b.getvalue()); continue
        a = np.array(im)
        bgra = a[::-1, :, [2, 1, 0, 3]].tobytes()
        mask_stride = ((s + 31) // 32) * 4
        mask = bytearray(mask_stride * s)  # all 0: alpha channel decides
        hdr = struct.pack('<IiiHHIIiiII', 40, s, s * 2, 1, 32, 0, len(bgra) + len(mask), 0, 0, 0, 0)
        blobs.append(hdr + bgra + bytes(mask))
    off = 6 + 16 * len(SIZES)
    data = struct.pack('<HHH', 0, 1, len(SIZES))
    for s, b in zip(SIZES, blobs):
        data += struct.pack('<BBBBHHII', s % 256, s % 256, 0, 0, 1, 32, len(b), off); off += len(b)
    with open(path, 'wb') as f:
        f.write(data + b''.join(blobs))


def main(argv):
    args = list(argv); png = None
    if '--png' in args:
        i = args.index('--png'); png = args[i + 1]; del args[i:i + 2]
    if len(args) != 2:
        print(__doc__.strip().splitlines()[0]); return 2
    game, out = args
    zpath = os.path.join(game, ZIP_REL)
    if not os.path.isfile(zpath):
        raise Fail('%s not found (expected the extracted game folder containing Media/)' % zpath)
    logo = decode_xds_dxt5(read_zip_entry(zpath, ENTRY))
    images = icon_images(logo)
    os.makedirs(os.path.dirname(os.path.abspath(out)), exist_ok=True)
    write_ico(images, out)
    if png:
        images[256].save(png)
    print('wrote %s (%s px) from %s:%s (%dx%d)' % (out, ', '.join(map(str, SIZES)), zpath, ENTRY, *logo.size))
    return 0


if __name__ == '__main__':
    try:
        sys.exit(main(sys.argv[1:]))
    except Fail as e:
        print('make_icon: error: %s' % e, file=sys.stderr); sys.exit(1)
