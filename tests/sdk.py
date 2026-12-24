"""Exercise a staged and relocated SDK without access to repository headers."""
import os
from pathlib import Path
import platform
import shlex
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
TARGET = {"x86_64": "linux-x86_64", "aarch64": "linux-arm64"}[platform.machine()]


class SDK(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        tmp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(tmp.cleanup)
        cls.prefix = Path(tmp.name) / "relocated sdk"
        stage = Path(tmp.name) / "stage"
        subprocess.run(["make", "-s", "install-sdk", "PREFIX=/opt/bluebird",
                        f"DESTDIR={stage}"], cwd=ROOT, check=True)
        (stage / "opt/bluebird").rename(cls.prefix)
        cls.bb = cls.prefix / "bin/bluebird"
        cls.vm = cls.prefix / "bin/bbvm"

    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.work = Path(tmp.name)
        self.example = self.prefix / "share/bluebird/examples/vector"
        self.env = {**os.environ, "BBVM_GC_STRESS": "1"}
        for key in ["BLUEBIRD_STDLIB", "CPATH", "C_INCLUDE_PATH", "CPLUS_INCLUDE_PATH"]:
            self.env.pop(key, None)

    def invoke(self, *args, fail=False):
        p = subprocess.run(args, cwd=self.work, capture_output=True, text=True,
                           timeout=30, env=self.env)
        self.assertNotIn("Sanitizer", p.stderr)
        self.assertNotIn("runtime error:", p.stderr)
        if fail:
            self.assertGreater(p.returncode, 0, p.stderr)
            return p.stderr
        self.assertEqual(p.returncode, 0, p.stderr)
        return p.stdout

    def sdk(self, *args):
        return self.invoke(self.bb, "sdk", *args).strip()

    def test_layout(self):
        self.assertEqual(self.sdk("--target"), TARGET)
        self.assertEqual(self.sdk("--abi"), "0.3")
        self.assertEqual(Path(self.sdk("--include-dir")).resolve(), self.prefix / "include")
        for f in ["include/bluebird.h", "include/bluebird_abi.h", "share/bluebird/LICENSE",
                  "share/bluebird/docs/sdk.md", "share/bluebird/std/math.bb"]:
            self.assertTrue((self.prefix / f).is_file(), f)
        (self.work / "app.bb").write_text("print(gcd(84, 30))\n")
        self.assertEqual(self.invoke(self.bb, "app.bb"), "6\n")

    def test_abi_guard(self):
        (self.work / "probe.c").write_text('#include <bluebird_abi.h>\n')
        self.invoke("cc", "-std=c17", "-pedantic-errors", "-I", self.sdk("--include-dir"),
                    "-fsyntax-only", "probe.c")
        shutil.copytree(self.prefix / "include", self.work / "broken")
        h = self.work / "broken/bluebird.h"
        h.write_text(h.read_text().replace("abi_major, abi_minor", "abi_minor, abi_major"))
        self.invoke("cc", "-std=c17", "-Ibroken", "-fsyntax-only", "probe.c", fail=True)

    def test_generation(self):
        shutil.copytree(self.example, self.work, dirs_exist_ok=True)
        generated = self.sdk("generate", "vector")
        self.assertEqual(generated, self.sdk("generate", self.work / "vector"))
        self.assertIn("bb_impl_dot_product", generated)
        self.assertNotIn("bb_impl_dot_report", generated)
        self.assertNotIn(str(self.work), generated)
        interface = self.work / "vector/vector.bbi"
        original = interface.read_text()
        for invalid in [original * 2, original.replace("dot_product", "missing"),
                        original.replace("dot_report", "missing")]:
            interface.write_text(invalid)
            self.invoke(self.bb, "sdk", "generate", "vector", fail=True)
        interface.write_text(original)
        manifest = self.work / "vector/bluebird.toml"
        manifest.write_text(manifest.read_text().replace('name = "vector"', 'name = "bad-name"'))
        self.invoke(self.bb, "sdk", "generate", "vector", fail=True)

    def test_zero_arity_and_multiple_exports(self):
        shutil.copytree(self.example, self.work, dirs_exist_ok=True)
        pkg = self.work / "vector"
        manifest = pkg / "bluebird.toml"
        manifest.write_text(manifest.read_text().replace('source = "vector.bb"', '')
                            .replace('["dot_product"]', '["zero", "answer"]'))
        (pkg / "vector.bbi").write_text("pub fn zero() -> int32\npub fn answer() -> int32\n")
        generated = self.sdk("generate", "vector")
        self.assertIn("bb_impl_zero", generated)
        self.assertIn("bb_impl_answer", generated)
        (pkg / "provider.c").write_text("""#include "exports.h"
static const BBApi *api;
static BBStatus bb_impl_zero(BBContext *c) {
    BBHandle h;
    if (api->integer(c, 0, &h)) return BB_PANIC;
    return api->result(c, h);
}
static BBStatus bb_impl_answer(BBContext *c) {
    BBHandle h;
    if (api->integer(c, 42, &h)) return BB_PANIC;
    return api->result(c, h);
}
BBStatus bb_module_init_v1(const BBApi *a, BBModule *m) {
    api = a;
    return bb_register_exports(a, m, NULL, NULL);
}
""")
        self.invoke("make", "-s", f"BLUEBIRD={self.bb}")
        (self.work / "main.bb").write_text("from vector import answer\nfrom vector import zero\n"
                                          "print(answer() + zero())\n")
        self.assertEqual(self.invoke(self.bb, "main.bb"), "42\n")

    def test_external_consumer(self):
        shutil.copytree(self.example, self.work, dirs_exist_ok=True)
        self.invoke("make", "-s", f"BLUEBIRD={self.bb}")
        self.invoke(self.bb, "build", "main.bb", "-o", "main.bbc")
        for args in [(self.bb, "main.bb"), (self.bb, "--module-root", ".", "main.bbc"),
                     (self.vm, "--module-root", ".", "main.bbc")]:
            self.assertEqual(self.invoke(*args), "dot = 23\n")
        self.assertIn("disabled", self.invoke(self.vm, "--no-native", "main.bbc", fail=True))
        (self.work / "bad.bb").write_text("from vector import dot_product\n"
                                        "print(dot_product(1e300, 0.0, 1e300, 0.0))\n")
        self.invoke(self.bb, "build", "bad.bb", "-o", "bad.bbc")
        errors = [self.invoke(exe, "--module-root", ".", "bad.bbc", fail=True)
                  for exe in (self.bb, self.vm)]
        self.assertEqual(*errors)
        self.assertIn("nonfinite dot product", errors[0])
        self.assertIn("at vector.dot_product (native)", errors[0])
        self.assertIn("bad.bb:2", errors[0])
        self.assertIn("nonfinite dot product", self.invoke(self.bb, "bad.bb", fail=True))
        # The same caller and interface must also work with a pure source implementation.
        pkg = self.work / "vector"
        manifest = pkg / "bluebird.toml"
        manifest.write_text(manifest.read_text().split("[native]")[0])
        source = pkg / "vector.bb"
        source.write_text((pkg / "vector.bbi").read_text().splitlines()[0] +
                          "\n    return x1 * x2 + y1 * y2\n" + source.read_text())
        self.invoke(self.bb, "build", "main.bb", "-o", "pure.bbc")
        for exe in (self.bb, self.vm):
            self.assertEqual(self.invoke(exe, "--no-native", "pure.bbc"), "dot = 23\n")

    def test_generated_types(self):
        shutil.copytree(self.example, self.work, dirs_exist_ok=True)
        pkg = self.work / "vector"
        manifest = pkg / "bluebird.toml"
        manifest.write_text(manifest.read_text().replace('source = "vector.bb"', ''))
        (pkg / "vector.bbi").write_text(
            "pub fn dot_product(op: callable, x: ref int32) -> none | !ValueError\n")
        generated = self.sdk("generate", "vector")
        for s in ["BB_REF", "BB_CALLABLE", "BB_NONE", "ValueError"]:
            self.assertIn(s, generated)
        (self.work / "probe.c").write_text(generated + """
static BBStatus bb_impl_dot_product(BBContext *ctx) { (void)ctx; return BB_PANIC; }
""")
        self.invoke("cc", "-I", self.sdk("--include-dir"), *shlex.split(self.sdk("--cflags")),
                    "probe.c", *shlex.split(self.sdk("--ldflags")), "-o", "probe.so")


if __name__ == "__main__":
    unittest.main()
