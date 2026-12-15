"""Extract one entry of a Forza 3 game zip (compression method 21 = Xbox XMemCompress LZX) to a file.
zip_lzx_extract.py ZIP ENTRY OUT [--window-bits 17]
Needs tools/unlzx.exe, built from tools/unlzx.c with libmspack's lzxd.c:
  devenv.bat clang -O2 -w -I third_party\\rexglue-sdk\\thirdparty\\libmspack\\libmspack\\mspack tools\\unlzx.c
      third_party\\rexglue-sdk\\thirdparty\\libmspack\\libmspack\\mspack\\lzxd.c -o tools\\unlzx.exe
Reads only from the zip; writes OUT and OUT.lzx."""
import os, struct, subprocess, sys, zipfile
a = sys.argv[1:]; wb = 17
if '--window-bits' in a: i = a.index('--window-bits'); wb = int(a[i + 1]); del a[i:i + 2]
zpath, entry, out = a
z = zipfile.ZipFile(zpath); info = z.getinfo(entry)
with open(zpath, 'rb') as f:
    f.seek(info.header_offset); h = f.read(30)
    nl, el = struct.unpack('<HH', h[26:30]); f.seek(info.header_offset + 30 + nl + el)
    comp = f.read(info.compress_size)
if info.compress_type != 21:
    open(out, 'wb').write(z.read(entry)); sys.exit(0)
# Blocks: [FF, usize(2 BE), csize(2 BE)] or [csize(2 BE)] (usize 0x8000), then csize bytes of LZX.
p = 0; raw = bytearray(); total = 0
while p < len(comp):
    if comp[p] == 0xFF:
        us, cs = struct.unpack('>HH', comp[p + 1:p + 5]); p += 5
    else:
        us = 0x8000; cs = struct.unpack('>H', comp[p:p + 2])[0]; p += 2
    if cs == 0: break
    raw += comp[p:p + cs]; p += cs; total += us
open(out + '.lzx', 'wb').write(raw)
exe = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'unlzx.exe')
r = subprocess.run([exe, out + '.lzx', out, str(info.file_size), str(wb)])
print('entry', entry, 'size', info.file_size, 'framed total', total, 'exit', r.returncode)
