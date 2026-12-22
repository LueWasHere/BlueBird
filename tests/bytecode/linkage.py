"""Native interfaces, portable linkage and independent wire vectors."""
import subprocess
import unittest
import callables
from callables import BUILD, call, load
from fixtures import image, words, PRINT, RET, NONE

MANIFEST = '''format = 1
[module]
name = "sample"
version = "1.0.0"
interface = "sample.bbi"
[native]
abi = "0.1"
functions = ["twice"]
[native.targets]
linux-arm64 = "lib/sample.so"
'''
DECL = "pub fn twice(x: int32) -> int32\n"


def vector(sig=words(1, 0, 5, 0), module=words(1, 1, 2, 65536),
           exports=words(1, 0, 3, 0), code=load(0, 1) + call() + PRINT + RET):
    names = [b"<entry>", b"sample", b"1.0.0", b"twice"]
    pool = words(4) + b"".join(b"\x0f" + words(len(n)) + n for n in names)
    data = image(code, tables={1: pool}, extra=[(9, 1, sig), (10, 1, module), (11, 1, exports)])
    return data[:6] + b"\2" + data[7:]


class Linkage(unittest.TestCase):
    invoke = callables.Functions.invoke

    def setUp(self):
        callables.Functions.setUp(self)
        self.pkg = self.root / "sample"
        self.pkg.mkdir()
        self.manifest = self.pkg / "bluebird.toml"
        self.interface = self.pkg / "sample.bbi"
        self.manifest.write_text(MANIFEST)
        self.interface.write_text(DECL)
        self.src.write_text("from sample import twice\nprint(0)\nprint(twice(21))\nf = twice\nprint(f(4))\n")

    def test_wire(self):
        self.img.write_bytes(vector())
        self.invoke("verify", self.img)
        for bad in [vector(code=b"\xb3\x0c" + words(0, 1) + RET),
                    vector(code=b"\xb2\0" + words(0, 0, 0) + b"\1\0" + RET),
                    vector(sig=words(1, 1, 3, 4, 2, 5, 0)),
                    vector(sig=words(1, 0, 5, 17)),
                    vector(sig=words(1, 0, 19, 0)), vector(sig=words(1, 0, NONE, 0)),
                    vector(module=words(1, 1, 2, 1)), vector(module=words(1, 1, 3, 65536)),
                    vector(exports=words(0)), vector(exports=words(1, 1, 3, 0)),
                    vector(exports=words(2, 0, 3, 0, 0, 3, 0)),
                    vector(sig=words(2, 0, 5, 0, 0, 5, 0)),
                    vector(code=b"\xb2\0" + words(0, 1, 0) + b"\0\0" + RET)]:
            self.img.write_bytes(bad)
            self.invoke("verify", self.img, error="")

    def test_native(self):
        self.invoke("build", self.src, "-o", self.img)
        self.invoke("verify", self.img)
        self.assertIn("CALL_EXTERNAL", self.invoke("disasm", self.img))
        self.assertIn("sample", self.invoke("inspect", self.img))
        self.assertNotIn(b"sample.so", self.img.read_bytes())
        for path, vm in [(self.img, True), (self.img, False), (self.src, False)]:
            self.assertEqual(self.invoke(path, vm=vm, error="sample"), "")
        self.host("0\n42\n8\n")

    def host(self, expected):
        for args in [[], ["mismatch"]]:
            p = subprocess.run([BUILD / "linkage-test", self.img, *args],
                               capture_output=True, text=True, timeout=5)
            self.assertEqual(p.returncode, int(bool(args)), p.stderr)
            self.assertEqual(p.stdout, "" if args else expected)

    def test_vector_example(self):
        self.manifest.write_text(MANIFEST.replace("twice", "dot_product").replace(
            "[native]", 'source = "sample.bb"\n[native]'))
        args = "(x1: float64, y1: float64, x2: float64, y2: float64)"
        report = f"pub fn dot_report{args} -> string\n"
        self.interface.write_text(f"pub fn dot_product{args} -> float64\n" + report)
        (self.pkg / "sample.bb").write_text(report +
            '    return f"dot = {dot_product(x1, y1, x2, y2)}"\n')
        self.src.write_text("from sample import dot_report\nprint(dot_report(2.0, 3.0, 4.0, 5.0))\n")
        self.invoke("build", self.src, "-o", self.img)
        self.assertIn("dot_product", self.invoke("disasm", self.img))

    def test_mixed(self):
        self.manifest.write_text(MANIFEST.replace("[native]", 'source = "sample.bb"\n[native]'))
        other = "pub fn report(x: int32) -> int32\n"
        self.interface.write_text(other + DECL)
        self.src.write_text("from sample import report\nprint(report(20))\n")
        source = self.pkg / "sample.bb"
        source.write_text(other + "    return twice(x)\n")
        self.invoke("build", self.src, "-o", self.img)
        self.host("40\n")
        for bad in [DECL, other.replace("x:", "y:"), other.replace("int32", "int64")]:
            source.write_text(bad + "    return 1\n")
            self.invoke("build", self.src, "-o", self.img, error="")

    def test_reference(self):
        self.manifest.write_text(MANIFEST.replace("[native]", 'source = "sample.bb"\n[native]'))
        fn = "pub fn increment(x: ref int32) -> none\n"
        self.interface.write_text(DECL + fn)
        (self.pkg / "sample.bb").write_text(fn + "    @x = x + 1\n")
        start = "from sample import increment\nx: int32 = 10\nr = ref x\n"
        self.src.write_text(start + "increment(r)\nf = increment\nf(r)\nprint(x)\n")
        self.invoke("build", self.src, "-o", self.img)
        self.host("12\n")
        for arg in ["x", "1"]:
            self.src.write_text(start + f"increment({arg})\n")
            self.invoke("build", self.src, "-o", self.img)
            p = subprocess.run([BUILD / "linkage-test", self.img], capture_output=True)
            self.assertEqual(p.returncode, 1)
            self.assertIn(b"reference", p.stderr)

    def test_shared_signature(self):
        self.interface.write_text(DECL + DECL.replace("twice", "again"))
        self.manifest.write_text(MANIFEST.replace('["twice"]', '["twice", "again"]'))
        self.invoke("build", self.src, "-o", self.img)
        self.invoke("verify", self.img)
        data = self.img.read_bytes()
        pos = int.from_bytes(data[232:240], "little")
        self.assertEqual(data[pos:pos+4], words(1))

    def test_native_ref_and_throw(self):
        self.interface.write_text(DECL.replace("x: int32", "x: ref int32"))
        self.src.write_text("""from sample import twice
x: int32 = 5
r = ref x
fn forward(a: ref int32) -> int32 { return twice(a) }
print(forward(r))
f = twice
print(f(r))
print(x)
x = -1
try { twice(r) }
catch err: Error { print(err.message) }
""")
        self.invoke("build", self.src, "-o", self.img)
        p = subprocess.run([BUILD / "linkage-test", self.img, "ref"], capture_output=True, text=True)
        self.assertEqual(p.returncode, 0, p.stderr)
        self.assertEqual(p.stdout, "10\n20\n20\nnegative\n")

    def test_portable(self):
        self.invoke("build", self.src, "-o", self.img)
        original = self.img.read_bytes()
        self.manifest.write_text(MANIFEST.replace("linux-arm64", "linux-x86_64"))
        self.invoke("build", self.src, "-o", self.img)
        self.assertEqual(self.img.read_bytes(), original)
        self.manifest.write_text(MANIFEST.split("[native]")[0] + 'source = "sample.bb"\n')
        (self.pkg / "sample.bb").write_text(DECL + "    return x * 2\n")
        self.assertEqual(self.invoke(self.src), "0\n42\n8\n")
        (self.root / "sample.bb").write_text("")
        self.invoke(self.src, error="ambiguous")

    def test_uncaught(self):
        self.src.write_text("from sample import twice\ntwice(-1)\n")
        self.invoke("build", self.src, "-o", self.img)
        p = subprocess.run([BUILD / "linkage-test", self.img], capture_output=True, text=True)
        self.assertEqual(p.returncode, 1)
        self.assertIn("sample.twice (native)", p.stderr)
        self.assertIn("app.bb:2", p.stderr)

    def test_files(self):
        self.manifest.write_bytes(MANIFEST.encode() + b"#\xff")
        self.invoke("build", self.src, "-o", self.img, error="")
        self.manifest.write_text(MANIFEST)
        outside = self.root / "outside.bbi"
        self.interface.rename(outside)
        self.interface.symlink_to(outside)
        self.invoke("build", self.src, "-o", self.img, error="")

    def test_invalid(self):
        for decl in [DECL * 2, DECL + "    return x\n", DECL[4:], DECL.split(" ->")[0],
                     DECL.replace(": int32", ""), DECL.replace("x:", "x: int32, x:"),
                     DECL.replace(": int32", ": none"), DECL + "print(1)\n"]:
            self.interface.write_text(decl)
            self.invoke("build", self.src, "-o", self.img, error="")
        self.interface.write_text(DECL)
        for bad in [MANIFEST + 'a = "b"\n', MANIFEST.replace("1.0.0", "01.0.0"),
                    MANIFEST.replace("sample.bbi", "../sample.bbi"), MANIFEST * 2]:
            self.manifest.write_text(bad)
            self.invoke("build", self.src, "-o", self.img, error="")


if __name__ == "__main__":
    unittest.main()
