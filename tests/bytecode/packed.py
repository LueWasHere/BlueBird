"""Independent BBVM 0.2 vectors for type names and dynamic operands."""
from pathlib import Path
import subprocess
import tempfile
import unittest
from fixtures import PRINT, RET, image, words

BUILD = Path(__file__).resolve().parents[2] / "build"


def profile(code, tables=None):
    data = image(code, tables=tables, extra=[(i, 1, words(0)) for i in range(9, 12)])
    return data[:6] + bytes([2]) + data[7:]


class Packed(unittest.TestCase):
    def check(self, data, error=None, output=b""):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "test.bbc"
            path.write_bytes(data)
            for exe in ["bluebird", "bbvm"]:
                with self.subTest(exe=exe):
                    p = subprocess.run([BUILD / exe, path], timeout=5, capture_output=True)
                    self.assertEqual(p.returncode, int(bool(error)), p.stderr)
                    self.assertEqual(p.stdout, output)
                    if error:
                        self.assertIn(error, p.stderr)
                    else:
                        self.assertFalse(p.stderr)

    def test_names(self):
        for name in [b"Packet", b"bytes", b"resource", b"callable"]:
            with self.subTest(name=name):
                pool = words(2) + b"".join(bytes([15]) + words(len(n)) + n
                                           for n in (b"<entry>", name))
                data = profile(RET, {1: pool, 2: words(1, 1) + bytes([1]) + words(0),
                                     5: words(1, 1, 0, 0, 0)})
                self.check(data, None if name == b"Packet" else b"reserved type name")

    def test_concat(self):
        cast = bytes([0xa0, 8]) + words(0, 26, 0)
        for op in (0x27, 0xa2):
            with self.subTest(op=op):
                data = profile(cast + bytes([op, 0]) + words(0, 0, 0) + PRINT + RET)
                if op == 0x27:
                    self.check(data, output=b"<bytes>\n")
                else:
                    self.check(data, b"expected strings")


if __name__ == "__main__":
    unittest.main()
