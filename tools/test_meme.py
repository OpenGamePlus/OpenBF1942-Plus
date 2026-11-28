import struct
import unittest

from meme import parse


def sstr(s):
    return bytes([len(s)]) + s.encode("latin-1")


def record(name, cls, payload):
    return struct.pack("<IHH", 8 + len(payload), name, cls) + payload


class MemeTest(unittest.TestCase):
    # Table: 1 NameNode, 2 TransformNode, 3 StringData, 4 "Hud/Icon"
    HEAD = sstr("MemeFile 2.0") + sstr("dice::meme::NameNode") + sstr("dice::meme::TransformNode") + \
        sstr("dice::meme::StringData") + sstr("Hud/Icon") + sstr("")

    def test_tree(self):
        text = record(4, 3, struct.pack("<I", 4) + b"a.tg")       # a named StringData leaf
        null = record(0, 0, b"")                                     # a null object (next node)
        inner = record(0, 2, null + struct.pack("<4f", -43, 0, 64, 64) + text)
        outer = record(0, 2, null + struct.pack("<4f", 90, 525, 64, 64) + inner)
        table, root = parse(self.HEAD + struct.pack("<H", 1) + outer)
        self.assertEqual(table[4], "Hud/Icon")
        self.assertEqual(root.cls, "NameNode")
        (o,) = root.kids
        self.assertEqual(o.fields, {"x": 90, "y": 525, "width": 64, "height": 64})
        self.assertEqual([k.cls for k in o.kids], ["", "TransformNode"])
        i = o.kids[1]
        self.assertEqual(i.fields["x"], -43)
        self.assertEqual((i.kids[1].name, i.kids[1].fields), ("Hud/Icon", {"value": "a.tg"}))

    def test_leaf_not_scanned(self):
        # a string whose bytes look like a record stays text
        fake = struct.pack("<IHH", 8, 0, 2)
        table, root = parse(self.HEAD + struct.pack("<H", 1) + record(4, 3, struct.pack("<I", 8) + fake))
        self.assertEqual(root.kids[0].kids, [])
        self.assertEqual(root.kids[0].fields["value"], fake.decode("latin-1"))

    def test_rejects(self):
        with self.assertRaises(ValueError):
            parse(sstr("MemeFile 1.0") + sstr(""))
        with self.assertRaises(ValueError):
            parse(self.HEAD + struct.pack("<H", 4))  # root class index names no class
