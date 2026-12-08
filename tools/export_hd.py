#!/usr/bin/env python3
"""Export original Zeliard graphics into the HD override naming scheme.

The pictures are the copyrighted game art.  They are written only to the
directory you name (default ./hd-export, which this repo gitignores).  Do not
commit that directory or copy it into the tree you push.

    python3 tools/export_hd.py /path/to/the/game/files ./hd-export

Artists replace a PNG in place (any multiple of the original cell, for example
32x32 for an 8x8 cell) and point the port at the folder with --hd or hd= in
zeliard.ini.  See REMAKE.md for the names.

What this writes
  tiles/mpp1..mpp9,mppa,mppb/cell_XX.png   cavern tile banks (cells 01-3F)
  tiles/dchr/cell_XX.png                   shared decoration cells (40+)
  hero/cell_XX.png                         fman.grp, coloured with palette 0
  enemy/bankNN/cell_XX.png                 the 18 enemy/boss banks
  town/tiles/N/cell_XX.png                 cpat / mpat / dpat
  town/npc/N/cell_XX.png                   mman / cman
  town/hero/cell_XX.png                    tman.grp
  sheets/<name>.png                        grp2png contact sheets, when the
                                           extracted/ tree is present

screen/frame.png, mouth/roka.png and ui/encounter.png are accepted by the
loader (see REMAKE.md) but are full pictures rather than cell banks; paint
those from a screenshot of the port, with a transparent playfield.
"""
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from palette import MCGA  # noqa: E402
from sardec import decompress, parse_container  # noqa: E402

try:
    from PIL import Image
except ImportError:
    sys.exit("export_hd.py needs Pillow (python3-pil)")

# Indices match port/gfx.c and port/town.c (0-based SAR entry, variant B).
MPP = list(range(74, 85))          # ZELRES3
DCHR = 54
FMAN = 51
ENP = [56, 64, 57, 65, 58, 66, 59, 67, 60, 68, 61, 69, 62, 70, 63, 71, 72, 73]
TOWN_TILES = [33, 34, 35]           # ZELRES2 cpat/mpat/dpat
TOWN_NPC = [29, 30]                 # mman/cman
TMAN = 31
PAL2 = [
    0x00, 0x01, 0x02, 0x03, 0x08, 0x09, 0x0A, 0x0B,
    0x10, 0x11, 0x12, 0x13, 0x18, 0x19, 0x1A, 0x1B,
]


def sar_names(folder):
    found = {}
    for name in os.listdir(folder):
        low = name.lower()
        if low in ("zelres1.sar", "zelres2.sar", "zelres3.sar"):
            found[int(low[6]) - 1] = os.path.join(folder, name)
    return found


def read_entry(path, index):
    with open(path, "rb") as f:
        raw = f.read()
    count = struct.unpack_from("<I", raw, 0)[0] // 4
    if index < 0 or index >= count:
        raise IndexError(index)
    off = struct.unpack_from("<I", raw, index * 4)[0]
    length = struct.unpack_from("<I", raw, off)[0]
    return raw[off + 4:off + 4 + length]


def load(path, index):
    payload = read_entry(path, index)
    kind, parts = parse_container(payload)
    if kind == "raw":
        return parts[0]
    # Variant B is what every driver but EGA uses.  A plain container has one stream.
    stream = parts[-1]
    return decompress(stream)


def cell_png(px, mask, path):
    im = Image.new("RGBA", (8, 8), (0, 0, 0, 0))
    for y in range(8):
        for x in range(8):
            if mask and not mask[y][x]:
                continue
            c = px[y][x]
            rgb = MCGA[c & 63]
            im.putpixel((x, y), (rgb[0], rgb[1], rgb[2], 255))
    os.makedirs(os.path.dirname(path), exist_ok=True)
    im.save(path)


def decode48(blob, index):
    c = blob[index * 48:(index + 1) * 48]
    if len(c) < 48:
        return None, None
    px, mask = [], []
    for row in range(8):
        r = c[row * 6:row * 6 + 6]
        a, b, cc = (r[0] << 8) | r[1], (r[2] << 8) | r[3], (r[4] << 8) | r[5]
        bits = [(((cc >> (15 - x)) & 1) << 2) | (((b >> (15 - x)) & 1) << 1) | ((a >> (15 - x)) & 1)
                for x in range(16)]
        px.append([((bits[2 * k] << 3) | bits[2 * k + 1]) for k in range(8)])
        mask.append([1] * 8)
    return px, mask


def decode32(blob, index, pal):
    off = index * 32
    c = blob[off:off + 32]
    if len(c) < 32:
        c = c + bytes(32 - len(c))
    px, mask = [], []
    for row in range(8):
        a = (c[row * 4] << 8) | c[row * 4 + 1]
        b = (c[row * 4 + 2] << 8) | c[row * 4 + 3]
        m = a | b
        d = (m | (m >> 1) | (m << 1)) & 0xFFFF
        row_px, row_m = [], []
        for k in range(8):
            x0, x1 = 2 * k, 2 * k + 1
            left = ((b >> (15 - x0)) & 1) << 1 | ((a >> (15 - x0)) & 1)
            right = ((b >> (15 - x1)) & 1) << 1 | ((a >> (15 - x1)) & 1)
            drawn = ((d >> (14 - 2 * k)) & 3) != 0
            row_m.append(1 if drawn else 0)
            row_px.append(pal[left << 2 | right] if drawn else 0)
        px.append(row_px)
        mask.append(row_m)
    return px, mask


def dump_cells(blob, n, step, decode, folder, skip0=True):
    written = 0
    for i in range(n):
        if skip0 and i == 0:
            continue
        px, mask = decode(blob, i)
        if px is None:
            break
        cell_png(px, mask, os.path.join(folder, "cell_%02x.png" % i))
        written += 1
    return written


def main():
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    game = sys.argv[1]
    out = sys.argv[2] if len(sys.argv) > 2 else "hd-export"
    sars = sar_names(game)
    if set(sars) != {0, 1, 2}:
        sys.exit("need zelres1.sar, zelres2.sar and zelres3.sar in %s" % game)
    os.makedirs(out, exist_ok=True)
    total = 0

    banks = "123456789ab"
    for i, idx in enumerate(MPP):
        blob = load(sars[2], idx)
        n = min(len(blob) // 48, 0x40)
        folder = os.path.join(out, "tiles", "mpp" + banks[i])
        total += dump_cells(blob, n, 48, decode48, folder)
    dchr = load(sars[2], DCHR)
    n = min(len(dchr) // 48, 0x40)
    for i in range(n):
        px, mask = decode48(dchr, i)
        if px is None:
            break
        cell_png(px, mask, os.path.join(out, "tiles", "dchr", "cell_%02x.png" % (0x40 + i)))
        total += 1

    fman = load(sars[2], FMAN)
    n = min((len(fman) - 0x333 + 31) // 32, 256) if len(fman) > 0x333 else 0
    body = fman[0x333:]
    folder = os.path.join(out, "hero")
    for i in range(n):
        px, mask = decode32(body, i, PAL2)
        cell_png(px, mask, os.path.join(folder, "cell_%02x.png" % i))
        total += 1

    for bi, idx in enumerate(ENP):
        blob = load(sars[2], idx)
        n = min(len(blob) // 32, 256)
        folder = os.path.join(out, "enemy", "bank%02d" % bi)
        total += dump_cells(blob, n, 32, lambda b, i: decode32(b, i, PAL2), folder, skip0=False)

    for ti, idx in enumerate(TOWN_TILES):
        blob = load(sars[1], idx)
        # town banks start at +0x100 (port/town.c)
        body = blob[0x100:] if len(blob) > 0x100 else blob
        n = min(len(body) // 48, 256)
        folder = os.path.join(out, "town", "tiles", str(ti))
        total += dump_cells(body, n, 48, decode48, folder, skip0=False)
    for ni, idx in enumerate(TOWN_NPC):
        blob = load(sars[1], idx)
        body = blob[0x100:] if len(blob) > 0x100 else blob
        n = min(len(body) // 48, 256)
        folder = os.path.join(out, "town", "npc", str(ni))
        total += dump_cells(body, n, 48, decode48, folder, skip0=False)
    tman = load(sars[1], TMAN)
    n = min(len(tman) // 48, 64)
    folder = os.path.join(out, "town", "hero")
    total += dump_cells(tman, n, 48, decode48, folder, skip0=False)

    print("exported %d cells to %s" % (total, out))
    print("these files are copyrighted game art; do not commit them")


if __name__ == "__main__":
    main()
