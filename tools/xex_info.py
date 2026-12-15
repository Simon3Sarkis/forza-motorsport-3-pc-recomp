"""Print the identity of an Xbox 360 XEX2 file (title ID, media ID, version, disc, image base,
entry point, original PE name, XDK libraries) and its SHA-1.
xex_info.py <default.xex> [...]"""
import hashlib, struct, sys


def ver(v):
    return f"{v >> 28}.{(v >> 24) & 0xF}.{(v >> 8) & 0xFFFF}.{v & 0xFF}"


def info(path):
    data = open(path, "rb").read()
    print(f"== {path}")
    print(f"size {len(data)}, SHA-1 {hashlib.sha1(data).hexdigest().upper()}")
    if data[:4] != b"XEX2":
        print("not an XEX2 file")
        return
    flags, pe_off, _, sec_off, count = struct.unpack(">IIIII", data[4:24])
    print(f"module flags 0x{flags:08X}, PE data at 0x{pe_off:X}")
    for i in range(count):
        key, val = struct.unpack(">II", data[24 + 8 * i:32 + 8 * i])
        if key == 0x00040006:
            media, v, base, title, plat, etype, disc, ndisc, save = struct.unpack(">IIIIBBBBI", data[val:val + 24])
            print(f"title ID {title:08X}, media ID {media:08X}, version {ver(v)} (base {ver(base)}), "
                  f"disc {disc} of {ndisc}, savegame ID {save:08X}")
        elif key == 0x00010100:
            print(f"entry point 0x{val:08X}")
        elif key == 0x00010201:
            print(f"image base 0x{val:08X}")
        elif key == 0x00018002:
            cks, ts = struct.unpack(">II", data[val:val + 8])
            import datetime
            print(f"PE timestamp {datetime.datetime.fromtimestamp(ts, datetime.timezone.utc):%Y-%m-%d %H:%M} UTC")
        elif key == 0x000183FF:
            n = struct.unpack(">I", data[val:val + 4])[0]
            print(f"original PE name {data[val + 4:val + n].split(b'\0')[0].decode('latin1')}")
        elif key == 0x000200FF:
            n = struct.unpack(">I", data[val:val + 4])[0]
            libs = []
            for o in range(val + 4, val + n, 16):
                name = data[o:o + 8].split(b"\0")[0].decode("latin1")
                ma, mi, bu, qf = struct.unpack(">HHHH", data[o + 8:o + 16])
                libs.append(f"{name} {ma}.{mi}.{bu}")
            print("libraries: " + ", ".join(libs))
        elif key == 0x000103FF:
            n = struct.unpack(">I", data[val:val + 4])[0]
            blob = data[val + 4:val + n]
            names = [s.decode("latin1") for s in blob.split(b"\0") if s.endswith((b".xex", b".dll", b".exe"))]
            print("imports from: " + ", ".join(sorted(set(names))))
        elif key == 0x00030000:
            print(f"system flags 0x{val:08X}")
        elif key == 0x000406FF:  # multidisc media IDs
            n = struct.unpack(">I", data[val:val + 4])[0]
            ids = struct.unpack(f">{(n - 4) // 4}I", data[val + 4:val + n])
            print("multidisc media IDs: " + " ".join(f"{t:08X}" for t in ids))
        elif key == 0x000407FF:  # alternate title IDs
            n = struct.unpack(">I", data[val:val + 4])[0]
            ids = struct.unpack(f">{(n - 4) // 4}I", data[val + 4:val + n])
            print("alternate title IDs: " + " ".join(f"{t:08X}" for t in ids))
    # Security info: image size and the load address
    img_size = struct.unpack(">I", data[sec_off + 4:sec_off + 8])[0]
    load = struct.unpack(">I", data[sec_off + 0x110:sec_off + 0x114])[0]
    print(f"image size 0x{img_size:X}, load address 0x{load:08X}")


for p in sys.argv[1:]:
    info(p)
