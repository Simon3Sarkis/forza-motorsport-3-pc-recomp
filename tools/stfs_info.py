"""Print the header of Xbox 360 STFS content packages (CON / LIVE / PIRS): kind, content type, title
ID, media ID, version, display name, licence entries, size and SHA-1.
stfs_info.py <package> [...]"""
import hashlib, struct, sys

CONTENT_TYPES = {0x00000002: "marketplace content (DLC)", 0x000B0000: "title update",
                 0x00000001: "saved game", 0x00010000: "profile", 0x00007000: "installed game",
                 0x000D0000: "arcade title", 0x00080000: "game demo"}


def info(path):
    with open(path, "rb") as f:
        head = f.read(0xA000)
        f.seek(0)
        sha = hashlib.sha1()
        size = 0
        while chunk := f.read(8 << 20):
            sha.update(chunk)
            size += len(chunk)
    magic = head[:4].decode("latin1")
    ctype, = struct.unpack(">I", head[0x344:0x348])
    meta_ver, = struct.unpack(">I", head[0x348:0x34C])
    media, ver, base = struct.unpack(">III", head[0x354:0x360])
    title, = struct.unpack(">I", head[0x360:0x364])
    disc, ndisc = head[0x366], head[0x367]
    name = head[0x411:0x411 + 0x80].decode("utf-16-be").split("\0")[0]
    lic = []
    for i in range(16):
        lid, bits, flags = struct.unpack(">QII", head[0x22C + 16 * i:0x22C + 16 * i + 16])
        if lid or bits or flags:
            lic.append(f"{lid:016X}/{bits:08X}/{flags:08X}")
    print(f"{path}\n  {magic}, {CONTENT_TYPES.get(ctype, f'type 0x{ctype:08X}')}, title {title:08X}, "
          f"media {media:08X}, version {ver:08X}, disc {disc}/{ndisc}, metadata v{meta_ver}\n"
          f"  name: {name}\n  licences: {', '.join(lic) or 'none'}\n"
          f"  size {size}, SHA-1 {sha.hexdigest().upper()}")


for p in sys.argv[1:]:
    info(p)
