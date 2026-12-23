"""File handles in source, embedded VM and standalone VM, with isolated files."""
import os
from pathlib import Path
import resource
import subprocess
import tempfile
import unittest

BUILD = Path(__file__).resolve().parents[2] / "build"


def limit_files():
    resource.setrlimit(resource.RLIMIT_NOFILE, (64, 64))


class Files(unittest.TestCase):
    def check(self, code, output, expected=None, large=False, limited=False, stress=True):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            src = root / "main.bb"
            src.write_text(code)
            img = root / "main.bbc"
            env = dict(os.environ, BBVM_GC_STRESS="1")
            env.pop("BLUEBIRD_STDLIB", None)
            if not stress:
                env.pop("BBVM_GC_STRESS", None)

            def run(exe, *args, cwd=root):
                p = subprocess.run([BUILD / exe, *args], cwd=cwd, env=env,
                                   capture_output=True, text=True, timeout=30,
                                   preexec_fn=limit_files if limited else None)
                self.assertEqual(p.returncode, 0, p.stderr)
                self.assertEqual(p.stderr, "")
                return p.stdout

            run("bluebird", "check", src)
            run("bluebird", "build", src, "--release", "--strip")
            run("bluebird", "verify", img)
            self.assertIn("OPEN_FILE", run("bluebird", "disasm", img))
            self.assertFalse((root / "data").exists())
            for exe, program in [("bluebird", src), ("bluebird", img), ("bbvm", img)]:
                with self.subTest(exe=exe, program=program.name), tempfile.TemporaryDirectory() as work:
                    path = Path(work) / "data"
                    if large:
                        with path.open("wb") as f:
                            f.seek(16 * 1024 * 1024)
                            f.write(b"end")
                    self.assertEqual(run(exe, "--no-native", program, cwd=work), output)
                    if expected is not None:
                        self.assertEqual(path.read_bytes(), expected)

    def test_text(self):
        self.check(r'''f = open("data", "w+")
print(f.write("one\ntwo"))
f.flush()
print(f.tell())
f.seek(0)
print(len(f.readline()), f.readline(), len(f.readline()))
f.seek(-3, 2)
f.write("six")
f.seek(0)
print(f.read(3))
f.truncate()
f.close()
print(read_text("data"))''', "7\n7\n4 two 0\none\none\n", b"one")

    def test_bytes(self):
        self.check('''from std.io import open
f = open("data", "x+b")
print(f.write([0, 255, Uint8(128), 10, 65]))
f.seek(0)
print(f.readline(), f.read(1), f.read(0), f.read(2))
f.seek(1)
f.write([254])
f.truncate(4)
f.close()
g = open("data", "rb")
print(g.read())
g.close()''', "5\n[0, 255, 128, 10] [65] [] []\n[0, 254, 128, 10]\n", bytes([0, 254, 128, 10]))

    def test_shared(self):
        self.check('''fn make() { return open("data", "r+") }
write_text("data", "abc")
f = make()
g = f
print(f.read(1), g.tell())
g.seek(1, 1)
print(f.read())
g.close()
f.close()
try { f.read(1) }
catch e: IOError { print(e.type) }''', "a 1\nc\nIOError\n")

    def test_append(self):
        self.check('''write_text("data", "abc")
f = open("data", "a+")
f.seek(0)
f.write("d")
f.seek(0)
print(f.read())
f.close()''', "abcd\n", b"abcd")

    def test_errors(self):
        cases = ['open("missing", "r")', 'open(".", "w")', 'open("data", "x")',
                 'open("data", "rbb")', 'open("data", "")', 'open("data", "rw")',
                 'open("", "w")', 'f.write("text")', 'f.write([1, -1])', 'f.write([256])',
                 'f.write([true])', 'f.read(1)', 'f.seek(-1)', 'f.seek(0, 3)',
                 'f.truncate(-1)', 'g.write("x")', 'g.read(-1)', 'g.truncate(0)']
        code = 'f = open("data", "wb")\ng = open("data", "r")\n'
        for expr in cases:
            code += 'try { ' + expr + ' }\ncatch e: IOError { print(e.type) }\n'
        self.check(code + 'f.close()\ng.close()', "IOError\n" * len(cases), b"")

    def test_stream(self):
        self.check('''f = open("data", "rb")
total = 0
while true
    chunk = f.read(65536)
    if len(chunk) == 0 { break }
    total = total + len(chunk)
print(total)
f.seek(-3, 2)
print(f.read(4))
f.close()''', "16777219\n[101, 110, 100]\n", large=True)

    def test_line_boundary(self):
        self.check(r'''f = open("data", "wt+")
f.write("abc\r\nlast")
f.seek(0)
print(f.readline(2), f.tell(), len(f.readline()), f.tell())
print(f.read(0) == "", f.read(50), f.read() == "")
f.close()''', "ab 2 3 5\ntrue last true\n")

    def test_no_gc_stress(self):
        self.check('''fn temporary()
    f = open("data", "a")
    f.write("a")
for i in 0..150
    temporary()
print(len(read_text("data")))''', "150\n", limited=True, stress=False)

    def test_bytecode(self):
        # Handwritten OPEN_FILE with two string constants and a named error.
        from fixtures import ABSENT, RET, image, words

        def vector(name=b"IOError", error=256, modes=0x28, minor=2):
            names = [b"<entry>", name, b"data", b"x"]
            pool = words(4) + b"".join(b"\x0f" + words(len(n)) + n for n in names)
            types = words(1, 1) + b"\x02" + words(ABSENT)
            code = bytes([0xc4, modes]) + words(0, error, 2, 3) + RET
            tables = [(i, 1, words(0)) for i in range(9, 12)] if minor == 2 else []
            data = image(code, tables={1: pool, 2: types}, extra=tables)
            return data[:6] + bytes([minor]) + data[7:]

        with tempfile.TemporaryDirectory() as tmp:
            img = Path(tmp) / "sample.bbc"
            for data, expected in [(vector(), 0), (vector(b"OtherError"), 1),
                                   (vector(error=18), 1), (vector(error=9999), 1),
                                   (vector(modes=0x38), 1), (vector(minor=1), 1)]:
                img.write_bytes(data)
                p = subprocess.run([BUILD / "bluebird", "verify", img], cwd=tmp,
                                   timeout=10, capture_output=True)
                self.assertEqual(p.returncode, expected, p.stderr)
                self.assertFalse((Path(tmp) / "data").exists())

    def test_collection_after_throw(self):
        self.check('''fn fail()
    f = open("data", "a")
    f.write(".")
    throw IOError("done")
for i in 0..150
    try { fail() }
    catch e: IOError { continue }
print(len(read_text("data")))''', "150\n", b"." * 150, limited=True)


if __name__ == "__main__":
    unittest.main()
