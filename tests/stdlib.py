"""Check the same standard library behavior from source and standalone images."""
import os
from pathlib import Path
import subprocess
import tempfile
import unittest

BUILD = Path(__file__).resolve().parents[1] / "build"


class StandardLibrary(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.app = self.root / "app.bb"
        self.image = self.root / "app.bbc"
        self.env = dict(os.environ)
        self.env.pop("BLUEBIRD_STDLIB", None)

    def invoke(self, exe, *args, error=None):
        p = subprocess.run([BUILD / exe, *args], cwd=self.root, env=self.env,
                           text=True, capture_output=True, timeout=10)
        self.assertEqual(p.returncode, 1 if error else 0, p.stderr)
        if error:
            self.assertIn(error, p.stderr)
        return p.stdout

    def both(self, program, expected):
        self.app.write_text(program)
        self.assertEqual(self.invoke("bluebird", self.app), expected)
        self.invoke("bluebird", "build", self.app, "--strip")
        self.app.unlink()
        self.env["BLUEBIRD_STDLIB"] = str(self.root / "missing")
        self.assertEqual(self.invoke("bbvm", self.image), expected)

    def test_defaults(self):
        self.both("""write_text("data", join(reverse(split(trim(" blue bird "), " ")), "-"))
append_text("data", "!")
print(read_text("data"), gcd(54, 24), basename("/tmp/test"))
print(sum([1, 2]), clamp(8, 2, 3), min(1, 2), max(3, 4))
print(count([1, 2], 1), contains([1], 1), find("blue", "l"))
print(starts_with("blue", "b"), ends_with("bird", "rd"), join_path(dirname("/ab/c"), "d"))
""", "bird-blue! 6 test\n3 3 1 4\n1 true 1\ntrue true /ab/d\n")

    def test_defaults_in_dependency(self):
        (self.root / "helper.bb").write_text('pub fn clean(x) { return trim(x) }')
        self.both('from helper import clean\nfrom std.math import gcd\nprint(clean(" ok "), gcd(4,6), max(1,3))',
                  "ok 2 3\n")

    def test_local_priority(self):
        self.env["BLUEBIRD_STDLIB"] = str(self.root / "missing")
        (self.root / "other.bb").write_text("pub fn sum(x) { return 42 }")
        self.both("""from other import sum
fn gcd(a, b) { return a + b }
print(gcd(5, 6), sum([]), len("trim"))
""", "11 42 4\n")

    def test_lazy_loading(self):
        lib = self.root / "lib"
        lib.mkdir()
        (lib / "math.bb").write_text("pub fn gcd(a,b) { return 77 }")
        self.env["BLUEBIRD_STDLIB"] = str(lib)
        self.both("print(gcd(4, 2))", "77\n")

    def test_method_is_not_a_library_call(self):
        self.env["BLUEBIRD_STDLIB"] = str(self.root / "missing")
        self.both("""class Box
    fn trim() { return 7 }
box = Box()
print(box.trim())
""", "7\n")

    def test_private_helper(self):
        self.app.write_text('print(trim(" x "), space(" "))')
        self.invoke("bluebird", "check", self.app, error="undefined function 'space'")

    def test_math(self):
        self.both("""from std.math import gcd
from std.math import clamp
from std.math import min
from std.math import max
print(gcd(-54, 24), gcd(0, 0), gcd(0, -8))
print(min(1, 2), max(-2, 5), clamp(12, 0, 8), clamp(-3, 0, 8), clamp(3, 0, 8))
try { print(clamp(1, 3, 2)) }
catch e { print(e) }
""", "6 0 8\n1 5 8 0 3\ninvalid clamp bounds\n")

    def test_string(self):
        self.both(r"""from std.string import starts_with
from std.string import ends_with
from std.string import find
from std.string import trim
from std.string import split
from std.string import join
print(starts_with("blue", "bl"), ends_with("bird", "rd"), starts_with("", "x"))
print(find("aab", "ab"), find("éx", "x"), find("", ""), find("abc", "z"))
print(trim("  \tblue bird\n "), len(trim(" \r")))
print(join(split("::a::::b::", "::"), "|"), len(split("", ",")), len(join([], ",")))
try { print(split("a", "")) }
catch e { print(e) }
""", "true true false\n1 2 0 -1\nblue bird 0\n|a||b| 1 0\nempty separator\n")

    def test_local_and_std(self):
        (self.root / "math.bb").write_text("pub fn gcd(a,b) { return 99 }\npub fn local() { return gcd(1,2) }")
        self.both("from math import local\nfrom std.math import gcd\nprint(local(), gcd(6,9))", "99 3\n")

    def test_override(self):
        lib = self.root / "lib"
        lib.mkdir()
        self.env["BLUEBIRD_STDLIB"] = str(lib)
        (lib / "demo.bb").write_text("pub fn custom() { return 17 }")
        self.both("from std.demo import custom\nprint(custom())", "17\n")

    def test_io(self):
        self.app.write_text("""from std.io import write_text
from std.io import append_text
from std.io import read_text
write_text("data", "")
print(len(read_text("data")))
write_text("data", "blue")
append_text("data", "bird")
print(read_text("data"))
try { print(read_text("missing")) }
catch e: IOError { print(e.type) }
try { write_text(".", "no") }
catch e: IOError { print(e.type) }
""")
        data = self.root / "data"
        self.invoke("bluebird", "check", self.app)
        self.invoke("bluebird", "build", self.app)
        self.invoke("bluebird", "verify", self.image)
        asm = self.invoke("bluebird", "disasm", self.image)
        for opcode in ("READ_FILE", "WRITE_FILE", "APPEND_FILE"):
            self.assertIn(opcode, asm)
        self.assertFalse(data.exists())
        self.env["BBVM_GC_STRESS"] = "1"
        for exe, path in [("bluebird", self.app), ("bluebird", self.image), ("bbvm", self.image)]:
            self.assertEqual(self.invoke(exe, path), "0\nbluebird\nIOError\nIOError\n")
            self.assertEqual(data.read_bytes(), b"bluebird")

    def test_binary_roundtrip(self):
        payload = b"x\x00y\xff\n" * 1024
        (self.root / "bytes").write_bytes(payload)
        self.both("""from std.io import read_text
from std.io import write_text
write_text("copy", read_text("bytes"))
try { print(read_text(read_text("bytes"))) }
catch e: IOError { print(e.type) }
""", "IOError\n")
        self.assertEqual((self.root / "copy").read_bytes(), payload)

    def test_intrinsics_private(self):
        self.app.write_text('print(__read_file("data"))')
        self.invoke("bluebird", "check", self.app, error="undefined function")

    def test_collections(self):
        self.both("""from std.collections import reverse
from std.collections import sum
from std.collections import contains
from std.collections import count
xs = [1, 2, 2]
print(reverse(xs), xs, reverse([]))
print(sum(xs), sum([]), count(xs, 2), contains(xs, 3), contains(xs, 1))
""", "[2, 2, 1] [1, 2, 2] []\n5 0 2 false true\n")

    def test_path(self):
        self.both("""from std.path import basename
from std.path import dirname
from std.path import join_path
print(basename("/tmp/bird.bb"), dirname("/tmp/bird.bb"), dirname("bird.bb"))
print(join_path("/a", "b"), join_path("a/", "b"), join_path("a", "/b"))
print(dirname("/file"), basename("a/b/"), dirname("a/b/"))
""", "bird.bb /tmp .\n/a/b a/b /b\n/ b a\n")

    def test_file_bound(self):
        with (self.root / "huge").open("wb") as f:
            f.truncate((16 << 20) + 1)
        self.both("""from std.io import read_text
try { print(len(read_text("huge"))) }
catch e: IOError { print(e.type) }
""", "IOError\n")

    def test_integer_limits(self):
        self.both("""from std.math import gcd
print(gcd(-9223372036854775808, -1))
try { print(gcd(0, -9223372036854775808)) }
catch e: ValueError { print(e.type) }
""", "1\nValueError\n")

    def test_invalid(self):
        for name in ["std.missing", "std.", "std.math.more", "std..math"]:
            self.app.write_text(f"from {name} import gcd")
            self.invoke("bluebird", "check", self.app, error="missing module" if name == "std.missing" else "expected")


if __name__ == "__main__":
    unittest.main()
