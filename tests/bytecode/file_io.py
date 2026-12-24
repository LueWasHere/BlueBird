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


def limit_size():
    resource.setrlimit(resource.RLIMIT_CORE, (0, 0))
    resource.setrlimit(resource.RLIMIT_FSIZE, (4096, 4096))


class Files(unittest.TestCase):
    def check(self, code, output, expected=None, large=False, limited=False, stress=True,
              size_limit=False):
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
                limit = limit_files if limited else limit_size if size_limit else None
                p = subprocess.run([BUILD / exe, *args], cwd=cwd, env=env,
                                   capture_output=True, text=True, timeout=30,
                                   preexec_fn=limit if cwd != root else None)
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

    def test_shortcuts_collect_before_retry(self):
        # Three inherited descriptors leave exactly 61 available slots.
        # Stop before another open can recover on the shortcut's behalf.
        setup = '''fn temporary()
    f = open("data", "a")
    f.write(".")
for i in 0..61
    temporary()
'''
        for action, expected in [('print(len(read_text("data")))', b"." * 61),
                                 ('write_text("data", "fresh")', b"fresh"),
                                 ('append_text("data", "!")', b"." * 61 + b"!")]:
            with self.subTest(action=action):
                output = "61\n" if action.startswith("print") else ""
                self.check(setup + action, output, expected, limited=True, stress=False)

    def test_bytes_cast_version(self):
        from fixtures import RET, image, words

        with tempfile.TemporaryDirectory() as tmp:
            img = Path(tmp) / "cast.bbc"
            for minor in (1, 2):
                tables = [(i, 1, words(0)) for i in range(9, 12)] if minor == 2 else []
                for target in (16, 17, 24, 26, 27):
                    with self.subTest(minor=minor, target=target):
                        # Convert the entry name to bytes, then cast the result.
                        code = bytes([0xa0, 0x08]) + words(0, 26, 0)
                        code += bytes([0xa0, 0]) + words(0, target, 0)
                        data = image(code + RET, extra=tables)
                        img.write_bytes(data[:6] + bytes([minor]) + data[7:])
                        run = subprocess.run([BUILD / "bluebird", "verify", img],
                                             timeout=10, capture_output=True)
                        valid = minor == 2 and target in (16, 26)
                        self.assertEqual(run.returncode, 0 if valid else 1, run.stderr)

    def test_bytes_require_binary_mode(self):
        self.check('''f = open("data", "w+")
try { f.write(bytes("x")) }
catch e: IOError { print(e.type) }
try { f.read_bytes() }
catch e: IOError { print(e.type) }
f.close()''', "IOError\nIOError\n", b"")

    def test_packed_bytes(self):
        self.check('''f = open("data", "w+b")
f.write(bytes([0, 255, 65]))
f.seek(0)
block: bytes = f.read_bytes(2)
print(len(block), block[0], block[1])
print(f.read_bytes(1) == bytes("A"), len(f.read_bytes(1)))
f.seek(0)
print(f.read(3)[1])
f.close()''', "2 0 255\ntrue 0\n255\n", bytes([0, 255, 65]))

    def test_live_handles_survive_retry(self):
        self.check('''files = []
for i in 0..61
    append(files, open("data", "a"))
try { write_text("data", "wrong") }
catch e: IOError { print(e.type) }
files[0].write("alive")
for f in files
    f.close()
print(read_text("data"))''', "IOError\nalive\n", b"alive", limited=True)

    def test_size_limit(self):
        for operation, state, length in [
                ('f.write("ab")', b"\0" * 4095 + b"a", 4096),
                ('f.truncate(4097)', b"", 4095)]:
            with self.subTest(operation=operation):
                self.check('''f = open("data", "w")
f.seek(4095)
try { ''' + operation + ''' }
catch e: IOError { print(e.type, f.tell()) }
f.close()
print("continued")''', f"IOError {length}\ncontinued\n", state, size_limit=True)

    def test_shortcut_size_limit(self):
        self.check('''f = open("data", "w")
f.truncate(4096)
f.close()
try { append_text("data", "x") }
catch e: IOError { print(e.type) }
try { write_text("data", read_text("data") + "x") }
catch e: IOError { print(e.type) }
print(len(read_text("data")))''', "IOError\nIOError\n4096\n", b"\0" * 4096, size_limit=True)

    def test_virtual_file(self):
        path = Path("/proc/version")
        if not path.is_file() or path.stat().st_size != 0:
            self.skipTest("requires Linux procfs")
        content = path.read_bytes()
        self.assertGreater(len(content), 8)
        self.check('''f = open("/proc/version", "rb")
print(f.read(8))
print(f.tell())
f.seek(0)
print(len(f.readline()), len(f.read(1)))
f.close()
print(len(read_text("/proc/version")))''',
                   f"{list(content[:8])}\n8\n{len(content.splitlines(True)[0])} 0\n{len(content)}\n")

    def test_read_limits(self):
        self.check('''f = open("data", "rb")
try { f.read(1048577) }
catch e: IOError { print(e.type, f.tell()) }
print(len(f.read(1048576)))
f.seek(16777216)
print(f.read(1048577), f.read())
f.close()''', "IOError 0\n1048576\n[101, 110, 100] []\n", large=True)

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
