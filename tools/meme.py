#!/usr/bin/env python3
"""Reader for MemeFile 2.0 menus (menu/<name> in menu.rfa, no extension). Stdlib only.

Spec: docs/formats/meme.md

Usage: meme.py <BF1942_DIR> <mod> <file> [name filter]   print the object tree (or the paths to matching names)
"""
import struct
import sys

from conscript import load_mod

VERSION = "MemeFile 2.0"
CLASS_PREFIX = "dice::meme::"
LEAVES = {"StringData", "FloatData", "IntData", "BoolData"}  # no child objects: their bytes are not scanned
# Payloads read field by field (TransformNode::onStream: Node's next node, X, Y, Width, Height, transformed node);
# "obj" is an object record, a number that many bytes of its own.
LAYOUTS = {"TransformNode": ["obj", 16, "obj"]}


class Node:
    def __init__(self, cls, name, at, size):
        self.cls, self.name, self.at, self.size = cls, name, at, size  # cls without the dice::meme:: prefix
        self.kids, self.own = [], b""  # own: the payload bytes outside the children, in order
        self.fields = {}

    def walk(self, depth=0):
        yield depth, self
        for k in self.kids:
            yield from k.walk(depth + 1)


def _sstr(d, p):
    if p >= len(d):
        raise ValueError("meme: truncated string table")
    n = d[p]
    if p + 1 + n > len(d):
        raise ValueError("meme: truncated string table")
    return d[p + 1:p + 1 + n].decode("latin-1"), p + 1 + n


def _fields(n):
    b, c = n.own, n.cls
    if c == "TransformNode" and len(b) == 16:
        n.fields = dict(zip(("x", "y", "width", "height"), struct.unpack("<4f", b)))
    elif c == "StringData" and len(b) >= 4:
        (ln,) = struct.unpack_from("<I", b)
        n.fields = {"value": b[4:4 + ln].decode("latin-1")}
    elif c == "FloatData" and len(b) == 4:
        n.fields = {"value": struct.unpack("<f", b)[0]}
    elif c == "IntData" and len(b) == 4:
        n.fields = {"value": struct.unpack("<i", b)[0]}
    elif c == "BoolData" and len(b) == 1:
        n.fields = {"value": b[0] != 0}


def parse(d):
    """MemeFile bytes -> (string table, root Node). Objects are framed by their size; children are found by scanning
    a payload for records whose class index names a dice::meme:: class (a heuristic, see the spec)."""
    s, p = _sstr(d, 0)
    if s != VERSION:
        raise ValueError(f"meme: not a {VERSION} file ({s!r})")
    table = [""]
    while True:
        s, p = _sstr(d, p)
        if not s:
            break
        table.append(s)
    classes = {i for i, t in enumerate(table) if t.startswith(CLASS_PREFIX)}
    if p + 2 > len(d):
        raise ValueError("meme: no root object")
    (rc,) = struct.unpack_from("<H", d, p)
    if rc not in classes:
        raise ValueError("meme: root class index out of the table")

    def record(q, end):  # (size, name, class) of an object record at q, else None
        if q + 8 > end:
            return None
        size, name, cls = struct.unpack_from("<IHH", d, q)
        if name >= len(table) or size < 8 or q + size > end:
            return None
        if cls not in classes and not (cls == 0 and size == 8):  # class 0: a null object or a reference by name
            return None
        return size, name, cls

    def child(r, end):
        size, name, cls = record(r, end)
        c = Node(table[cls][len(CLASS_PREFIX):] if cls else "", table[name], r, size)
        body(c, r + 8, r + size)
        return c

    def body(n, start, end):
        if n.cls in LAYOUTS:  # read as the class streams itself; a mismatch falls back to the scan
            r, own, kids = start, bytearray(), []
            for f in LAYOUTS[n.cls]:
                if f == "obj":
                    if not record(r, end):
                        break
                    kids.append(child(r, end))
                    r += kids[-1].size
                elif r + f <= end:
                    own += d[r:r + f]
                    r += f
                else:
                    break
            else:
                if r == end:
                    n.kids, n.own = kids, bytes(own)
                    _fields(n)
                    return
        r, own = start, bytearray()
        while r < end:
            k = None if n.cls in LEAVES else record(r, end)
            if k:
                n.kids.append(child(r, end))
                r += k[0]
            else:
                own.append(d[r])
                r += 1
        n.own = bytes(own)
        _fields(n)

    root = Node(table[rc][len(CLASS_PREFIX):], "", p, len(d) - p)
    body(root, p + 2, len(d))
    return table, root


def main(argv):
    if len(argv) < 4:
        print(__doc__.strip().splitlines()[-1], file=sys.stderr)
        return 2
    vm = load_mod(argv[1], argv[2])
    _, root = parse(vm.vfs.read(argv[3].lower()))
    pat = argv[4].lower() if len(argv) > 4 else None
    path = []
    for depth, n in root.walk():
        del path[depth:]
        path.append(n)
        line = "  " * depth + f"{n.cls or '-'} {n.name!r} {n.size}" + (f" {n.fields}" if n.fields else "")
        if not pat:
            print(line)
        elif pat in n.name.lower():
            for i, a in enumerate(path):
                print("  " * i + f"{a.cls or '-'} {a.name!r}" + (f" {a.fields}" if a.fields else ""))
            print()
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
