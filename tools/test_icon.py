import unittest

import icon


class Icon(unittest.TestCase):
    def test_coverage(self):  # a square of half the side with a hole, and half a pixel
        square = icon.polygons("M0,0L256,0L256,256L0,256ZM64,64L128,64L128,128L64,128ZM384,384L448,384L448,512L384,512Z")
        cover = icon.coverage(square, 4)
        self.assertEqual([[round(v, 3) for v in row] for row in cover], [[0.75, 1, 0, 0], [1, 1, 0, 0], [0, 0, 0, 0], [0, 0, 0, 0.5]])
        self.assertRaises(ValueError, icon.polygons, "M0,0Q1,1,2,2Z")

    def test_up_to_date(self):  # not the .ico: how its PNG packs depends on the zlib
        for name, data in icon.make((icon.ROOT / "dist/icon/icon.svg").read_text(encoding="utf-8")).items():
            if not name.endswith(".ico"):
                self.assertEqual((icon.ROOT / name).read_bytes().replace(b"\r\n", b"\n") if name.endswith("xml") else (icon.ROOT / name).read_bytes(), data, name)


if __name__ == "__main__":
    unittest.main()
