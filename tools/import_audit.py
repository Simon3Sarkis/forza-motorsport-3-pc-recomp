"""Audit a XEX's kernel/XAM imports against the SDK: implemented (REX_EXPORT), stub (REX_EXPORT_STUB),
variable, or missing (no registration at all).
import_audit.py <default.xex> <dumped image .bin> <sdk dir> [--all]"""
import os, re, struct, sys

xex_path, bin_path, sdk = sys.argv[1:4]
show_all = "--all" in sys.argv
xex = open(xex_path, "rb").read()
img = open(bin_path, "rb").read()
BASE = 0x82000000

# Import libraries optional header
count = struct.unpack(">I", xex[20:24])[0]
hdr = None
for i in range(count):
    key, val = struct.unpack(">II", xex[24 + 8 * i:32 + 8 * i])
    if key == 0x000103FF:
        hdr = val
size, str_size, nlib = struct.unpack(">III", xex[hdr:hdr + 12])
# The string table holds the library names, each padded to a 4-byte boundary (the pad can hold junk).
names, pos, end = [], hdr + 12, hdr + 12 + str_size
while pos < end and len(names) < nlib:
    z = xex.index(b"\0", pos)
    names.append(xex[pos:z].decode())
    pos = (z + 1 + 3) & ~3
o = hdr + 12 + str_size
imports = []  # (lib, ordinal, type)
for _ in range(nlib):
    lsize, = struct.unpack(">I", xex[o:o + 4])
    name_index, rec_count = struct.unpack(">HH", xex[o + 36:o + 40])
    lib = names[name_index]
    for r in range(rec_count):
        addr, = struct.unpack(">I", xex[o + 40 + 4 * r:o + 44 + 4 * r])
        value, = struct.unpack(">I", img[addr - BASE:addr - BASE + 4])
        imports.append((lib, value & 0xFFFF, value >> 24))
    o += lsize

# Export tables: ordinal -> (name, kind)
tables = {}
for mod, rel in (("xboxkrnl.exe", "src/kernel/xboxkrnl/export_table.inc"), ("xam.xex", "src/kernel/xam/export_table.inc")):
    t = {}
    for m in re.finditer(r"XE_EXPORT\(\w+,\s*0x([0-9A-Fa-f]+),\s*(\w+),\s*(\w+)", open(os.path.join(sdk, rel)).read()):
        t[int(m.group(1), 16)] = (m.group(2), m.group(3))
    tables[mod] = t

impl, stub = set(), set()
for root, _, files in os.walk(os.path.join(sdk, "src")):
    for f in files:
        if f.endswith((".cpp", ".h", ".inc")):
            s = open(os.path.join(root, f), encoding="utf-8", errors="replace").read()
            impl.update(re.findall(r"REX_(?:EXPORT|HOOK_RAW|HOOK)\(__imp__(\w+)", s))
            stub.update(re.findall(r"REX_EXPORT_STUB\(__imp__(\w+)", s))

seen = {}
for lib, ordn, typ in imports:
    key = (lib, ordn)
    seen[key] = max(seen.get(key, 0), typ)

rows = []
for (lib, ordn), typ in sorted(seen.items(), key=lambda x: (x[0][0], tables.get(x[0][0], {}).get(x[0][1], ("",))[0])):
    name, kind = tables.get(lib, {}).get(ordn, (f"ordinal_{ordn:03X}", "?"))
    if kind == "kVariable" or typ == 0:
        status = "variable"
    elif name in impl:
        status = "implemented"
    elif name in stub:
        status = "STUB"
    else:
        status = "MISSING"
    rows.append((lib, ordn, name, status))

from collections import Counter
for lib in sorted({r[0] for r in rows}):
    c = Counter(r[3] for r in rows if r[0] == lib)
    print(f"{lib}: {sum(c.values())} imports: " + ", ".join(f"{k} {v}" for k, v in sorted(c.items())))
for lib, ordn, name, status in rows:
    if show_all or status in ("STUB", "MISSING"):
        print(f"  {status:11} {lib:12} {ordn:04X} {name}")
