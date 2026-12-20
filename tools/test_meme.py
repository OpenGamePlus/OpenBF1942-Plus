import struct
import unittest

from meme import LAYOUTS, layout, parse


def sstr(s):
    return bytes([len(s)]) + s.encode("latin-1")


def record(name, cls, payload):
    return struct.pack("<IHH", 8 + len(payload), name, cls) + payload


NULL = record(0, 0, b"")


class MemeTest(unittest.TestCase):
    # Table: 1 NameNode, 2 TransformNode, 3 StringData, 4 "Hud/Icon"
    HEAD = sstr("MemeFile 2.0") + sstr("dice::meme::NameNode") + sstr("dice::meme::TransformNode") + \
        sstr("dice::meme::StringData") + sstr("Hud/Icon") + sstr("")

    def test_tree(self):
        text = record(4, 3, struct.pack("<I", 4) + b"a.tg")       # a named StringData leaf
        inner = record(0, 2, NULL + struct.pack("<4f", -43, 0, 64, 64) + text)
        outer = record(0, 2, NULL + struct.pack("<4f", 90, 525, 64, 64) + inner)
        table, root = parse(self.HEAD + struct.pack("<H", 1) + outer)  # root: NameNode, its next node is outer
        self.assertEqual(table[4], "Hud/Icon")
        self.assertEqual(root.cls, "NameNode")
        self.assertTrue(root.decoded)
        o = root.fields["next_node"]
        self.assertEqual({k: o.fields[k] for k in ("x", "y", "width", "height")},
                         {"x": 90, "y": 525, "width": 64, "height": 64})
        self.assertEqual([(k.role, k.cls) for k in o.kids], [("next_node", ""), ("transformed_node", "TransformNode")])
        i = o.fields["transformed_node"]
        self.assertEqual(i.fields["x"], -43)
        self.assertEqual(i.as_dict()["transformed_node"], {"class": "StringData", "name": "Hud/Icon", "value": "a.tg"})
        self.assertIsNone(i.as_dict()["next_node"])

    def test_leaf_not_scanned(self):
        # a string whose bytes look like a record stays text
        fake = struct.pack("<IHH", 8, 0, 2)
        table, root = parse(self.HEAD + struct.pack("<H", 1) + record(4, 3, struct.pack("<I", 8) + fake))
        s = root.fields["next_node"]
        self.assertEqual(s.kids, [])
        self.assertEqual(s.fields["value"], fake.decode("latin-1"))

    def test_size_mismatch_falls_back(self):
        # a TransformNode with 4 stray bytes is not decoded, but its children are still found by the scan
        bad = record(0, 2, NULL + struct.pack("<4f", 1, 2, 3, 4) + NULL + b"\0\0\0\0")
        _, root = parse(self.HEAD + struct.pack("<H", 1) + bad)
        n = root.fields["next_node"]
        self.assertFalse(n.decoded)
        self.assertEqual(n.fields, {})
        self.assertEqual(len(n.kids), 2)

    def test_rejects(self):
        with self.assertRaises(ValueError):
            parse(sstr("MemeFile 1.0") + sstr(""))
        with self.assertRaises(ValueError):
            parse(self.HEAD + struct.pack("<H", 4))  # root class index names no class

    def test_every_layout(self):
        # one synthetic record per class, built from its layout; every field must come back
        classes = sorted(LAYOUTS)
        idx = {c: i + 1 for i, c in enumerate(classes)}
        head = sstr("MemeFile 2.0") + b"".join(sstr("dice::meme::" + c) for c in classes) + sstr("Ref/Name") + sstr("")
        ref = len(classes) + 1
        item = record(0, idx["IntData"], struct.pack("<i", 7))
        enc = {"f": (struct.pack("<f", 1.5), 1.5), "i": (struct.pack("<i", -3), -3), "B": (b"\x02", 2),
               "b": (b"\x01", True), "c": (struct.pack("<I", 65), "A"), "s": (struct.pack("<I", 2) + b"ab", "ab"),
               "w": (struct.pack("<I", 2) + "hé".encode("utf-16-le"), "hé"), "p": (b"\x05a.tga", "a.tga")}
        for cls in classes:
            with self.subTest(cls=cls):
                payload, want = b"", {}
                for name, t in layout(cls):
                    if t == "o":
                        payload += record(ref, 0, b"")  # a reference by name
                        want[name] = {"ref": "Ref/Name"}
                    elif t == "L":
                        payload += item + NULL
                        want[name] = [{"class": "IntData", "value": 7}]
                    else:
                        payload += enc[t][0]
                        want[name] = enc[t][1]
                _, root = parse(head + struct.pack("<H", idx["NameNode"]) + record(0, idx[cls], payload))
                n = root.fields["next_node"]
                self.assertTrue(n.decoded)
                self.assertEqual(n.as_dict(), {"class": cls, **want})


if __name__ == "__main__":
    unittest.main()
