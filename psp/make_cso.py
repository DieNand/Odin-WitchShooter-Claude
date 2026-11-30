"""Packages the PSP build as a game disc image: NAME.iso and NAME.cso.

Some PSP emulators and front-ends only list disc images (.iso/.cso), not
EBOOT.PBP homebrew. This writes a minimal ISO 9660 image with the layout of a
PSP game disc and compresses it to CSO (CISO version 1, deflate).

    UMD_DATA.BIN
    PSP_GAME/PARAM.SFO          disc game metadata
    PSP_GAME/ICON0.PNG
    PSP_GAME/SYSDIR/EBOOT.BIN   the game program (the unencrypted PRX)
    PSP_GAME/USRDIR/            empty

The program is not encrypted. Emulators such as PPSSPP run it as is.

Usage: python make_cso.py GAME.prx ICON0.PNG OUTPUT_BASENAME
Standard library only.
"""

import struct
import sys
import zlib

SECTOR = 2048
TITLE = "Witch Shooter"
DISC_ID = "WTCH00001"  # 4 letters + 5 digits, like a real disc ID
VOLUME_ID = b"WITCH_SHOOTER"

# Fixed timestamps keep the image identical from build to build.
PVD_DATE = b"2026113000000000\0"  # YYYYMMDDHHMMSS + hundredths + UTC offset
NO_DATE = b"0000000000000000\0"
RECORD_DATE = bytes([2026 - 1900, 11, 30, 0, 0, 0, 0])


def both16(v):
    return struct.pack("<H", v) + struct.pack(">H", v)


def both32(v):
    return struct.pack("<I", v) + struct.pack(">I", v)


def padded(text, size):
    return text.ljust(size, b" ")


def sectors(size):
    return (size + SECTOR - 1) // SECTOR


def param_sfo():
    """PARAM.SFO for a disc game (category UG)."""
    entries = sorted(
        {
            "BOOTABLE": 1,
            "CATEGORY": "UG",
            "DISC_ID": DISC_ID,
            "DISC_NUMBER": 1,
            "DISC_TOTAL": 1,
            "DISC_VERSION": "1.00",
            "PARENTAL_LEVEL": 1,
            "PSP_SYSTEM_VER": "1.00",
            "REGION": 32768,
            "TITLE": TITLE,
        }.items()
    )
    max_len = {"CATEGORY": 4, "DISC_ID": 16, "DISC_VERSION": 8, "PSP_SYSTEM_VER": 8, "TITLE": 128}
    keys = b""
    index = b""
    data = b""
    for key, value in entries:
        if isinstance(value, int):
            fmt, raw, size = 0x0404, struct.pack("<I", value), 4
        else:
            fmt, raw, size = 0x0204, value.encode("utf-8") + b"\0", max_len[key]
            assert len(raw) <= size, key
        index += struct.pack("<HHIII", len(keys), fmt, len(raw), size, len(data))
        keys += key.encode("ascii") + b"\0"
        data += raw.ljust(size, b"\0")
    keys = keys.ljust((len(keys) + 3) // 4 * 4, b"\0")
    key_start = 20 + len(index)
    header = struct.pack("<4sIIII", b"\0PSF", 0x0101, key_start, key_start + len(keys), len(entries))
    return header + index + keys + data


def dir_record(name, extent, size, is_dir):
    """An ISO 9660 directory record. name is b"\\0" for "." and b"\\1" for ".."."""
    body = (
        bytes([0])  # extended attribute record length
        + both32(extent)
        + both32(size)
        + RECORD_DATE
        + bytes([0x02 if is_dir else 0x00, 0, 0])  # flags, file unit size, interleave gap
        + both16(1)  # volume sequence number
        + bytes([len(name)])
        + name
    )
    if len(name) % 2 == 0:
        body += b"\0"  # keep the record length even
    return bytes([len(body) + 1]) + body


def build_iso(prx, icon):
    umd_data = (DISC_ID + "|0000000000000001|0001|G").encode("ascii")
    sfo = param_sfo()

    # Sectors: 0-15 system area, 16 primary volume descriptor, 17 terminator,
    # 18-19 path tables, 20-23 directories, then the files.
    ROOT, PSP_GAME, SYSDIR, USRDIR = 20, 21, 22, 23
    files = [("UMD_DATA.BIN", umd_data), ("PARAM.SFO", sfo), ("ICON0.PNG", icon), ("EBOOT.BIN", prx)]
    extent = {}
    next_sector = 24
    for name, content in files:
        extent[name] = next_sector
        next_sector += sectors(len(content))
    total = next_sector

    def file_record(name, content):
        return dir_record(name.encode("ascii") + b";1", extent[name], len(content), False)

    def directory(own, parent, children):
        data = dir_record(b"\0", own, SECTOR, True) + dir_record(b"\1", parent, SECTOR, True) + b"".join(children)
        assert len(data) <= SECTOR
        return data.ljust(SECTOR, b"\0")

    # Children are sorted by name, as ISO 9660 requires.
    root = directory(ROOT, ROOT, [dir_record(b"PSP_GAME", PSP_GAME, SECTOR, True), file_record("UMD_DATA.BIN", umd_data)])
    psp_game = directory(
        PSP_GAME,
        ROOT,
        [
            file_record("ICON0.PNG", icon),
            file_record("PARAM.SFO", sfo),
            dir_record(b"SYSDIR", SYSDIR, SECTOR, True),
            dir_record(b"USRDIR", USRDIR, SECTOR, True),
        ],
    )
    sysdir = directory(SYSDIR, PSP_GAME, [file_record("EBOOT.BIN", prx)])
    usrdir = directory(USRDIR, PSP_GAME, [])

    # Path tables: every directory with its parent's number (1-based).
    dirs = [(b"\0", ROOT, 1), (b"PSP_GAME", PSP_GAME, 1), (b"SYSDIR", SYSDIR, 2), (b"USRDIR", USRDIR, 2)]

    def path_table(endian):
        out = b""
        for ident, ext, parent in dirs:
            out += bytes([len(ident), 0]) + struct.pack(endian + "I", ext) + struct.pack(endian + "H", parent) + ident
            if len(ident) % 2:
                out += b"\0"
        return out

    l_table, m_table = path_table("<"), path_table(">")

    pvd = bytearray(SECTOR)
    pvd[0] = 1
    pvd[1:6] = b"CD001"
    pvd[6] = 1
    pvd[8:40] = padded(b"PSP GAME", 32)  # system identifier
    pvd[40:72] = padded(VOLUME_ID, 32)
    pvd[80:88] = both32(total)  # volume space size
    pvd[120:124] = both16(1)  # volume set size
    pvd[124:128] = both16(1)  # volume sequence number
    pvd[128:132] = both16(SECTOR)  # logical block size
    pvd[132:140] = both32(len(l_table))
    pvd[140:144] = struct.pack("<I", 18)  # L path table
    pvd[148:152] = struct.pack(">I", 19)  # M path table
    pvd[156:190] = dir_record(b"\0", ROOT, SECTOR, True)
    pvd[190:318] = padded(b"", 128)  # volume set identifier
    pvd[318:446] = padded(b"", 128)  # publisher
    pvd[446:574] = padded(b"", 128)  # data preparer
    pvd[574:702] = padded(b"PSP GAME", 128)  # application
    pvd[702:813] = padded(b"", 111)  # copyright, abstract, bibliographic file ids
    pvd[813:830] = PVD_DATE  # creation
    pvd[830:847] = PVD_DATE  # modification
    pvd[847:864] = NO_DATE  # expiration
    pvd[864:881] = NO_DATE  # effective
    pvd[881] = 1  # file structure version

    terminator = bytearray(SECTOR)
    terminator[0] = 255
    terminator[1:6] = b"CD001"
    terminator[6] = 1

    image = bytearray(total * SECTOR)
    image[16 * SECTOR : 17 * SECTOR] = pvd
    image[17 * SECTOR : 18 * SECTOR] = terminator
    image[18 * SECTOR : 18 * SECTOR + len(l_table)] = l_table
    image[19 * SECTOR : 19 * SECTOR + len(m_table)] = m_table
    for sector, data in ((ROOT, root), (PSP_GAME, psp_game), (SYSDIR, sysdir), (USRDIR, usrdir)):
        image[sector * SECTOR : (sector + 1) * SECTOR] = data
    for name, content in files:
        start = extent[name] * SECTOR
        image[start : start + len(content)] = content
    return bytes(image)


def build_cso(iso):
    """CISO version 1: 24-byte header, block index, raw-deflate blocks.

    An index entry is a block's file offset; the top bit marks a block stored
    uncompressed. The last entry is the end of the data.
    """
    blocks = len(iso) // SECTOR
    pos = 24 + 4 * (blocks + 1)
    index = []
    body = bytearray()
    for i in range(blocks):
        block = iso[i * SECTOR : (i + 1) * SECTOR]
        packer = zlib.compressobj(9, zlib.DEFLATED, -15)
        packed = packer.compress(block) + packer.flush()
        if len(packed) < SECTOR:
            index.append(pos)
            body += packed
        else:
            index.append(pos | 0x80000000)
            packed = block
            body += block
        pos += len(packed)
    index.append(pos)
    header = struct.pack("<4sIQIBB2x", b"CISO", 24, len(iso), SECTOR, 1, 0)
    return header + struct.pack("<%dI" % (blocks + 1), *index) + bytes(body)


def main():
    if len(sys.argv) != 4:
        sys.exit(__doc__)
    prx_path, icon_path, out_base = sys.argv[1:]
    with open(prx_path, "rb") as f:
        prx = f.read()
    with open(icon_path, "rb") as f:
        icon = f.read()
    iso = build_iso(prx, icon)
    cso = build_cso(iso)
    with open(out_base + ".iso", "wb") as f:
        f.write(iso)
    with open(out_base + ".cso", "wb") as f:
        f.write(cso)
    print("Wrote %s.iso (%d KB) and %s.cso (%d KB)" % (out_base, len(iso) // 1024, out_base, len(cso) // 1024))


if __name__ == "__main__":
    main()
