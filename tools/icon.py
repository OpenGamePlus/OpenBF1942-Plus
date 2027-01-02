#!/usr/bin/env python3
"""The programs' icons out of dist/icon/icon.svg: a square of one colour with white letters.

python3 tools/icon.py [#rrggbb]   (a colour: also becomes the drawing's; each version has its own)
Writes dist/icon/icon.ico (Windows), icon.bmp (the window elsewhere) and android/res/drawable/icon_{back,front}.xml.
"""
import math
import re
import struct
import sys
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SIDE = 512  # the drawing's


def polygons(path):
    """The closed outlines of an SVG path of M, L and Z alone."""
    if set(re.findall("[A-Za-z]", path)) - set("MLZ"):
        raise ValueError("only M, L and Z are read")
    return [[tuple(map(float, p.split(","))) for p in re.split("[ML]", s)[1:]] for s in path.split("Z") if s]


def coverage(shapes, size, fine=8):
    """size x size values of 0 to 1, top row first: how much of each pixel the shapes (even-odd) cover."""
    out = [[0.0] * size for _ in range(size)]
    for line in range(size * fine):
        y, row = (line + 0.5) * SIDE / (size * fine), out[line // fine]
        cross = sorted(a[0] + (y - a[1]) * (b[0] - a[0]) / (b[1] - a[1])
                       for s in shapes for a, b in zip(s, s[1:] + s[:1]) if (a[1] <= y) != (b[1] <= y))
        for left, right in zip(cross[::2], cross[1::2]):
            left, right = left * size / SIDE, right * size / SIDE
            for x in range(int(left), min(size, math.ceil(right))):
                row[x] += (min(right, x + 1) - max(left, x)) / fine
    return out


def pixels(cover, colour):
    return [[bytes(round(c + (255 - c) * min(1, v)) for c in colour) for v in row] for row in cover]


def bmp_rows(rows, alpha):
    pad = b"" if alpha else bytes(-3 * len(rows) % 4)
    return b"".join(b"".join(p[::-1] + (b"\xff" if alpha else b"") for p in r) + pad for r in reversed(rows))


def png(rows):
    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", len(rows), len(rows), 8, 2, 0, 0, 0))
            + chunk(b"IDAT", zlib.compress(b"".join(b"\0" + b"".join(r) for r in rows), 9)) + chunk(b"IEND", b""))


def make(svg):
    """{path below the repository: bytes}"""
    colour = re.search(r'<rect [^>]*fill="(#[0-9a-f]{6})"', svg).group(1)
    rgb = bytes.fromhex(colour[1:])
    letters, small = (re.search(f'id="{i}"[^>]* d="([^"]+)"', svg).group(1) for i in ("letters", "small"))
    big = polygons(letters)

    def at(size):  # the small line is a smear below 128
        return pixels(coverage(big + (polygons(small) if size >= 128 else []), size), rgb)

    entries = []
    for size in (256, 64, 48, 32, 24, 16):
        rows = at(size)
        entries.append((size, png(rows) if size == 256 else struct.pack("<IiiHHIIiiII", 40, size, 2 * size, 1, 32, 0, 0, 0, 0, 0, 0)
                        + bmp_rows(rows, True) + bytes((size + 31) // 32 * 4 * size)))
    ico, offset = struct.pack("<HHH", 0, 1, len(entries)), 6 + 16 * len(entries)
    for size, data in entries:
        ico += struct.pack("<BBBBHHII", size % 256, size % 256, 0, 0, 1, 32, len(data), offset)
        offset += len(data)
    window = bmp_rows(at(64), False)
    bmp = struct.pack("<2sIHHI", b"BM", 54 + len(window), 0, 0, 54) + struct.pack("<IiiHHIIiiII", 40, 64, 64, 1, 24, 0, len(window), 0, 0, 0, 0) + window

    # Android cuts its own shape out of 108 x 108 and promises the circle of 66 in the middle: the letters go inside.
    points = [p for s in big for p in s]
    mid = [(min(p[i] for p in points) + max(p[i] for p in points)) / 2 for i in (0, 1)]
    scale = 33 / max(math.dist(p, mid) for p in points)
    head = '<?xml version="1.0" encoding="utf-8"?>\n<!-- made by tools/icon.py -->\n'
    ns = 'xmlns:android="http://schemas.android.com/apk/res/android"'
    back = f'{head}<shape {ns} android:shape="rectangle">\n  <solid android:color="{colour}"/>\n</shape>\n'
    front = (f'{head}<vector {ns} android:width="108dp" android:height="108dp" android:viewportWidth="108" android:viewportHeight="108">\n'
             f'  <group android:scaleX="{scale:.4f}" android:scaleY="{scale:.4f}" android:translateX="{54 - scale * mid[0]:.2f}" android:translateY="{54 - scale * mid[1]:.2f}">\n'
             f'    <path android:fillColor="#ffffff" android:fillType="evenOdd" android:pathData="{letters}"/>\n  </group>\n</vector>\n')
    return {"dist/icon/icon.ico": b"".join([ico] + [d for _, d in entries]), "dist/icon/icon.bmp": bmp,
            "android/res/drawable/icon_back.xml": back.encode(), "android/res/drawable/icon_front.xml": front.encode()}


def main():
    drawing = ROOT / "dist/icon/icon.svg"
    svg = drawing.read_text(encoding="utf-8")
    if len(sys.argv) > 1:
        if not re.fullmatch("#[0-9a-fA-F]{6}", sys.argv[1]):
            sys.exit(__doc__)
        svg = re.sub(r'(<rect [^>]*fill=")#[0-9a-f]{6}', lambda m: m.group(1) + sys.argv[1].lower(), svg)
    made = make(svg)
    drawing.write_text(svg, encoding="utf-8", newline="\n")
    for name, data in made.items():
        (ROOT / name).write_bytes(data)


if __name__ == "__main__":
    main()
