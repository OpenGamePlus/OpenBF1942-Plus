#!/usr/bin/env python3
"""Reader for Refractor AI path-finding maps (<Map>/Pathfinding/): the generic cell map (every <name>level<k>map.raw
and <type>info.raw) and the level-0 blocked grid. Stdlib only.

Spec: docs/formats/pathfinding.md

Usage: pathfinding.py <BF1942_DIR> <mod> <level> <file>   print size and blocked fraction
"""
import struct
import sys

from conscript import load_mod

FULL = 0xFFFFFFFF


def cells(d):
    """Generic cell map -> (header, cells). header: cells_x_log2, cells_z_log2, cell_log2, pixel_log2, bits_log2
    (log2 of cells per side, of a cell's side and a pixel's side in world units, of bits per pixel). cells: one tuple
    of 32-bit words per cell, row-major (z rows, x columns); a cell stored as an index into the file's table of
    uniform patterns is that pattern repeated."""
    if len(d) < 24:
        raise ValueError("cell map: truncated header")
    hx, hz, cl, pl, bl, ns = struct.unpack_from("<6i", d, 0)
    if not (0 <= hx <= 12 and 0 <= hz <= 12 and 0 <= pl <= cl <= 16 and 0 <= bl <= 5) or not 0 <= ns <= 1 << 16:
        raise ValueError(f"cell map: unsupported header {hx} {hz} {cl} {pl} {bl} {ns}")
    e = bl + 2 * (cl - pl) - 5
    words = 1 << e if e >= 0 else 1
    o = 24 + 4 * ns
    if o > len(d):
        raise ValueError("cell map: truncated pattern table")
    specials = struct.unpack_from(f"<{ns}I", d, 24)
    out = []
    for _ in range((1 << hx) * (1 << hz)):
        if o + 4 > len(d):
            raise ValueError("cell map: truncated")
        (cid,) = struct.unpack_from("<i", d, o)
        o += 4
        if cid < 0:
            if o + 4 * words > len(d):
                raise ValueError("cell map: truncated cell")
            out.append(struct.unpack_from(f"<{words}I", d, o))
            o += 4 * words
        elif cid < ns:
            out.append((specials[cid],) * words)
        else:
            raise ValueError(f"cell map: pattern {cid} out of the table")
    if o != len(d):
        raise ValueError("cell map: trailing data")
    return (hx, hz, cl, pl, bl), out


def parse(d):
    """Level-0 map -> (n, bytearray of n*n cells, 1 = blocked), row = z, column = x."""
    if len(d) < 32:
        raise ValueError("path map: truncated header")
    a, a2, b, level = struct.unpack_from("<4I", d, 0)
    if a != a2 or level != 0 or a > 8 or b > 10 or a + b > 13:
        raise ValueError(f"path map: unsupported header {a} {a2} {b} {level}")
    tiles, cells = 1 << a, 1 << b
    n, words = tiles * cells, cells * cells // 32
    grid = bytearray(n * n)
    o = 32
    for t in range(tiles * tiles):
        if o + 4 > len(d):
            raise ValueError("path map: truncated")
        (marker,) = struct.unpack_from("<I", d, o)
        o += 4
        tx, tz = t % tiles, t // tiles
        if marker == FULL:  # cells x cells bits, rows of cells / 32 words, bit 0 = lowest x
            if o + words * 4 > len(d):
                raise ValueError("path map: truncated tile")
            ws = struct.unpack_from(f"<{words}I", d, o)
            o += words * 4
            for r in range(cells):
                for wi in range(cells // 32):
                    w = ws[r * (cells // 32) + wi]
                    base = (tz * cells + r) * n + tx * cells + wi * 32
                    for bit in range(32):
                        if w >> bit & 1:
                            grid[base + bit] = 1
        elif marker == 1:  # whole tile blocked
            for r in range(cells):
                row = (tz * cells + r) * n + tx * cells
                grid[row:row + cells] = b"\x01" * cells
        elif marker != 0:
            raise ValueError(f"path map: unknown tile marker {marker:#x}")
    if o != len(d):
        raise ValueError("path map: trailing data")
    return n, grid


def main(argv):
    if len(argv) != 5:
        print(__doc__)
        return 2
    vm = load_mod(argv[1], argv[2])
    n, grid = parse(vm.vfs.read(f"bf1942/levels/{argv[3].lower()}/pathfinding/{argv[4].lower()}"))
    print(f"{n} x {n} cells, {sum(grid) / len(grid):.1%} blocked")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
