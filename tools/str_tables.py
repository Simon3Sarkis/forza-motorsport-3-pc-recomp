"""The game's string tables (Media/StringTables/<lang>.zip, LSB2 .str files, UTF-16BE).
str_tables.py dump <lang dir> <table> [word]     strings of one table (lang dir = an unpacked zip)
str_tables.py chars <work dir>                   per language: distinct characters of all its strings
                                                 (dirs <work dir>/<LANG>, unpacked with xmem/extract.py)"""
import glob, os, struct, sys


def load(path):
    d = open(path, 'rb').read()
    n = struct.unpack('>I', d[0x28:0x2c])[0]
    base = 0x2c + n * 6 + 6
    out = []
    for i in range(n):
        k, o = struct.unpack('>HI', d[0x2c + i * 6:0x32 + i * 6])
        p = e = base + o * 2
        while d[e:e + 2] != b'\0\0':
            e += 2
        out.append((k, d[p:e].decode('utf-16-be', 'replace')))
    return out


if __name__ == '__main__':
    if sys.argv[1] == 'dump':
        word = sys.argv[4].lower() if len(sys.argv) > 4 else ''
        for k, v in load(os.path.join(sys.argv[2], sys.argv[3] + '.str')):
            if word in v.lower():
                print(f'{k:5} {v!r}')
    elif sys.argv[1] == 'chars':
        for lang in sorted(os.listdir(sys.argv[2])):
            chars = set()
            for f in glob.glob(os.path.join(sys.argv[2], lang, '*.str')):
                for _, v in load(f):
                    chars.update(v)
            print(f'{lang:4} {len(chars):5} distinct, non-ASCII sample: '
                  + ''.join(sorted(c for c in chars if ord(c) > 127))[:50])
