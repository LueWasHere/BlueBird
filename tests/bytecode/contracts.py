"""Phase 4.3 audit cases across source, both runners and all image profiles."""
import os
import shutil
import subprocess
import unittest
import dynamic
import linkage
from linkage import BUILD

SETUP = """x: int32 = 10
r = ref x
fn mutate() { global x = 20; return 1 }
"""
FIRST = "fn first(a, b) { return a }\n"


class Contracts(unittest.TestCase):
    def setUp(self):
        linkage.Linkage.setUp(self)
        self.manifest.write_text(dynamic.CONFIG.replace('["twice"]', '["first", "bump", "problem"]'))
        self.interface.write_text("""pub fn first(x: int32, y: int32) -> int32
pub fn bump(x: ref int32, y: int32) -> int32
pub fn problem() -> none
""")
        lib = self.pkg / "lib"
        lib.mkdir()
        shutil.copyfile(BUILD / "contracts.so", lib / "sample.so")

    def launch(self, exe, *args, error=False):
        p = subprocess.run([BUILD / exe, *args], text=True, capture_output=True,
                           env={**os.environ, "BBVM_GC_STRESS": "1"}, timeout=10)
        self.assertEqual(p.returncode, int(error), p.stderr)
        self.assertNotIn("Sanitizer", p.stderr)
        self.assertNotIn("runtime error:", p.stderr)
        if error:
            self.assertIn("original (VectorError)", p.stderr)
            self.assertIn("at sample.problem (native)", p.stderr)
        return p.stdout

    def check(self, code, output, error=False):
        self.src.write_text(code)
        self.assertEqual(self.launch("bluebird", self.src, error=error), output)
        for flags in [[], ["--release"], ["--strip"], ["--release", "--strip"]]:
            self.launch("bluebird", "build", self.src, "-o", self.img, *flags)
            for runner in ("bluebird", "bbvm"):
                self.assertEqual(self.launch(runner, "--module-root", self.root,
                                             self.img, error=error), output)

    def test_snapshot(self):
        code = FIRST + SETUP + "print(first(r, mutate()))\n"
        self.check(code, "10\n")
        self.check(code + "unused = first\n", "10\n")

    def test_indirect(self):
        self.check(FIRST + SETUP + "f = first\nprint(f(r, mutate()))", "10\n")

    def test_native(self):
        self.check("from sample import first\nfrom sample import bump\n" + SETUP + """
print(first(r, mutate()))
x = 10
f = first
print(f(r, mutate()))
x = 10
print(bump(r, mutate()), x)
""", "10\n10\n21 21\n")

    def test_ref_result(self):
        self.check(FIRST + SETUP + """fn identity(a: ref int32) { return ref a }
print(first(identity(r), mutate()))
""", "10\n")

    def test_method(self):
        self.check("""class Holder { fn bump(x: ref int32) -> none { @x = x + 1 } }
obj = Holder()
a: int32 = 1
r = ref a
obj.bump(r)
Holder.bump(r)
print(a)
""", "3\n")

    def test_constructor(self):
        self.check("""class Counter { init(x: ref int32) { @x = x + 1 } }
a: int32 = 1
r = ref a
obj = Counter(r)
print(a)
""", "2\n")

    def test_inherited(self):
        self.check("""class Parent { fn bump(x: ref int32) { @x = x + 1 } }
class Child { init { super(Parent) } }
a: int32 = 1
r = ref a
obj = Child()
obj.bump(r)
print(a)
""", "2\n")

    def test_generic(self):
        for catch in ["Error", "VectorError"]:
            self.check("from sample import problem\ntry { problem() }\n"
                       "catch e: " + catch + " { print(e.type, e.message) }", "VectorError original\n")

    def test_rethrow(self):
        self.check("""from sample import problem
fn relay() {
    try { problem() }
    catch e: Error { throw e }
}
relay()
""", "", error=True)

    def test_uncaught(self):
        self.check("from sample import problem\nproblem()", "", error=True)


if __name__ == "__main__":
    unittest.main()
