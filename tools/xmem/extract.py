"""Unpack entries of the game's zips (LZX method 21 via work/xmemdec.exe, or stored) whose names
contain any of the given words (case-insensitive; none = all) into <out>/<entry>. Game data: write
under work/. Usage: python tools/xmem/extract.py <zip> <out folder> [word ...]"""
import os, struct, subprocess, sys, tempfile, zipfile

zpath, out, words = sys.argv[1], sys.argv[2], [w.lower() for w in sys.argv[3:]]
dec = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'work', 'xmemdec.exe')
tmp = os.path.join(tempfile.mkdtemp(), 'in')
f = zipfile.ZipFile(zpath)
n = 0
for i in f.infolist():
    if words and not any(w in i.filename.lower() for w in words):
        continue
    dst = os.path.join(out, i.filename)
    os.makedirs(os.path.dirname(dst) or '.', exist_ok=True)
    f.fp.seek(i.header_offset); h = f.fp.read(30)
    a, b = struct.unpack('<HH', h[26:30]); f.fp.read(a + b)
    d = f.fp.read(i.compress_size)
    if i.compress_type == 0:
        open(dst, 'wb').write(d)
    else:
        open(tmp, 'wb').write(d)
        if subprocess.run([dec, tmp, dst, str(i.file_size)]).returncode:
            print('failed', i.filename); continue
    n += 1
print(n, 'entries')
