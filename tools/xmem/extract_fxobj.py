"""Unpack every .fxobj (compiled shader effect) from the game folder, loose or inside its zips
(LZX method 21, via work/xmemdec.exe), into <out>/<zip path>/<entry>. Game data: write under work/.
Usage: python tools/xmem/extract_fxobj.py <game folder> <out folder>"""
import glob, os, struct, subprocess, sys, tempfile, zipfile

game, out = sys.argv[1], sys.argv[2]
dec = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'work', 'xmemdec.exe')
tmp = tempfile.mkdtemp()
n = 0
for p in glob.glob(os.path.join(game, '**', '*.fxobj'), recursive=True):
    dst = os.path.join(out, os.path.relpath(p, game))
    os.makedirs(os.path.dirname(dst), exist_ok=True)
    open(dst, 'wb').write(open(p, 'rb').read()); n += 1
for z in glob.glob(os.path.join(game, '**', '*.zip'), recursive=True):
    f = zipfile.ZipFile(z)
    for i in f.infolist():
        if not i.filename.lower().endswith('.fxobj'):
            continue
        dst = os.path.join(out, os.path.relpath(z, game), i.filename)
        os.makedirs(os.path.dirname(dst), exist_ok=True)
        f.fp.seek(i.header_offset); h = f.fp.read(30)
        a, b = struct.unpack('<HH', h[26:30]); f.fp.read(a + b)
        d = f.fp.read(i.compress_size)
        if i.compress_type == 0:
            open(dst, 'wb').write(d)
        else:
            src = os.path.join(tmp, 'in')
            open(src, 'wb').write(d)
            r = subprocess.run([dec, src, dst, str(i.file_size)])
            if r.returncode:
                print('failed', z, i.filename); continue
        n += 1
print(n, 'fxobj files')
