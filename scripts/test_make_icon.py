import struct
import unittest

import make_icon


class MakeIcon(unittest.TestCase):
    def test_the_ico_is_what_the_script_makes(self):
        self.assertEqual(make_icon.main(["--check"]), 0, "run python scripts/make_icon.py")

    def test_every_size_is_a_png(self):
        data = make_icon.ICO.read_bytes()
        count = struct.unpack("<HHH", data[:6])[2]
        self.assertEqual(count, len(make_icon.SIZES))
        for i in range(count):
            _, _, _, _, _, _, size, offset = struct.unpack("<BBBBHHII", data[6 + 16 * i:22 + 16 * i])
            self.assertEqual(data[offset:offset + 8], b"\x89PNG\r\n\x1a\n")


if __name__ == "__main__":
    unittest.main()
