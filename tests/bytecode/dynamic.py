"""Exercise the real dynamic linker only with locally built test providers."""
import os
import platform
import shutil
import subprocess
import unittest
import linkage
from linkage import BUILD, MANIFEST, DECL

TARGET = {"x86_64": "linux-x86_64", "aarch64": "linux-arm64"}[platform.machine()]
CONFIG = MANIFEST.replace("linux-arm64", TARGET)


class Dynamic(unittest.TestCase):
    invoke = linkage.Linkage.invoke

    def setUp(self):
        linkage.Linkage.setUp(self)
        self.manifest.write_text(CONFIG)
        self.lib = self.pkg / "lib" / "sample.so"
        self.lib.parent.mkdir()
        shutil.copyfile(BUILD / "sample.so", self.lib)
        self.marker = self.root / "events"
        self.command("build", self.src, "-o", self.img)
        self.args = ["--module-root", self.root, self.img]

    def command(self, *args, vm=False, error=None, events="", mode=""):
        exe = BUILD / ("bbvm" if vm else "bluebird")
        p = subprocess.run([exe, *args], cwd=self.root, text=True, timeout=10,
                           capture_output=True, env={**os.environ, "BB_TEST_MARKER": str(self.marker),
                           "BB_TEST_PROVIDER": mode, "BBVM_GC_STRESS": "1"})
        self.assertNotIn("Sanitizer", p.stderr)
        self.assertNotIn("runtime error:", p.stderr)
        self.assertEqual(p.returncode, int(error is not None), p.stderr)
        if error is not None:
            self.assertIn(error, p.stderr)
            self.assertEqual(p.stdout, "")
        self.assertEqual(self.marker.read_text() if self.marker.exists() else "", events)
        self.marker.unlink(missing_ok=True)
        return p.stdout

    def test_launch(self):
        for args, vm in [([self.src], False), (self.args, False), (self.args, True)]:
            self.assertEqual(self.command(*args, vm=vm, events="LISU"), "0\n42\n8\n")

    def test_metadata_only(self):
        self.command("check", self.src)
        for command in ["verify", "inspect", "disasm"]:
            self.command(command, self.img)
        self.img.write_bytes(self.img.read_bytes()[:-1])
        self.command(*self.args, error="")

    def test_disabled(self):
        subprocess.run([BUILD / "linkage-test", self.img, "disabled"], check=True)
        self.command("--no-native", self.src, error="disabled")
        for vm in (False, True):
            self.command("--no-native", *self.args, vm=vm, error="disabled")
            self.command(self.img, vm=vm, error="--module-root")
        self.src.write_text("print(7)\n")
        self.command("build", self.src, "-o", self.img)
        self.assertEqual(self.command("--no-native", self.src), "7\n")
        self.assertEqual(self.command("--no-native", self.img, vm=True), "7\n")

    def test_metadata_mismatch(self):
        for changed in [CONFIG.replace("1.0.0", "2.0.0"), CONFIG.replace("0.1", "0.2"),
                        CONFIG.replace("twice", "different"), CONFIG + "extra = 1\n",
                        CONFIG.replace(TARGET, "linux-arm64" if TARGET != "linux-arm64" else "linux-x86_64")]:
            self.manifest.write_text(changed)
            self.command(*self.args, vm=True, error="")
        self.manifest.write_text(CONFIG)
        self.interface.write_text(DECL.replace("int32", "int64"))
        self.command(*self.args, error="twice")

    def test_outside_root(self):
        outside = self.root / "outside.so"
        self.lib.rename(outside)
        self.lib.symlink_to(outside)
        self.command(*self.args, error="sample")
        self.command(self.src, error="sample")
        self.lib.unlink()
        self.command(*self.args, vm=True, error="sample")

    def test_invalid_binary(self):
        self.lib.write_bytes(b"not an ELF")
        self.command(*self.args, error=TARGET)

    def test_nested_project(self):
        nested = self.root / "nested"
        nested.mkdir()
        self.pkg.rename(nested / "sample")
        # A nested source resolves relative to its own file.
        app = nested / "other.bb"
        self.src.rename(app)
        self.assertEqual(self.command(app, events="LISU"), "0\n42\n8\n")
        trusted = self.root / "trusted"
        trusted.mkdir()
        (trusted / "sample").symlink_to(nested / "sample", target_is_directory=True)
        self.command("--module-root", trusted, self.img, vm=True, error="sample")

    def test_version_diagnostic(self):
        self.manifest.write_text(CONFIG.replace("1.0.0", "1.2.3"))
        self.command(*self.args, error="expected 1.0.0, found 1.2.3")

    def test_source_error_cleanup(self):
        self.src.write_text("from sample import twice\nprint(twice(-1))\n")
        self.command(self.src, error="negative", events="LISU")

    def test_mixed(self):
        self.manifest.write_text(CONFIG.replace("[native]", 'source = "sample.bb"\n[native]'))
        fn = "pub fn report(x: int32) -> int32\n"
        self.interface.write_text(DECL + fn)
        (self.pkg / "sample.bb").write_text(fn + "    return twice(x)\n")
        self.src.write_text("from sample import report\nprint(report(9))\n"
                            "try { report(-1) }\ncatch e: Error { print(e.message) }\n")
        self.command("build", self.src, "--strip", "-o", self.img)
        self.assertEqual(self.command(self.src, events="LISU"), "18\nnegative\n")
        self.assertEqual(self.command(*self.args, vm=True, events="LISU"), "18\nnegative\n")

    def test_registration(self):
        for mode in ["mismatch", "fail"]:
            self.command(*self.args, error="sample", mode=mode, events="LISU")
        shutil.copyfile(BUILD / "missing.so", self.lib)
        self.command(*self.args, vm=True, error="bb_module_init_v1", events="LU")

    def test_all_metadata_before_load(self):
        second = self.root / "zeta"
        second.mkdir()
        (second / "bluebird.toml").write_text(CONFIG.replace("sample", "zeta").replace("twice", "other"))
        (second / "zeta.bbi").write_text(DECL.replace("twice", "other"))
        self.src.write_text("from zeta import other\n" + self.src.read_text())
        self.command("build", self.src, "-o", self.img)
        self.command(*self.args, error="zeta")


if __name__ == "__main__":
    unittest.main()
