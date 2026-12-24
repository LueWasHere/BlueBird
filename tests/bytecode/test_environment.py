"""Run the native test helpers through source and both BBVM launchers."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]
BUILD = ROOT / "build"


class Environment(unittest.TestCase):
    def test_process_and_temp_directory(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            package = BUILD / "packages/testenv"
            if package.is_dir():
                shutil.copytree(package, root / "testenv")
            outside = root / "outside"
            outside.mkdir()
            sentinel = outside / "keep"
            sentinel.write_text("untouched")
            source = (ROOT / "tests/testlib/environment.bb").read_text()
            (root / "main.bb").write_text(source.replace("OUTSIDE_PATH", str(outside)))

            def run(exe, *args):
                result = subprocess.run([BUILD / exe, *args], cwd=root, text=True,
                                        capture_output=True, timeout=10)
                self.assertEqual(result.returncode, 0, result.stderr)
                self.assertEqual(result.stderr, "")
                return result.stdout.splitlines()

            run("bluebird", "build", "main.bb", "--release", "--strip")
            for exe, path in (("bluebird", "main.bb"), ("bluebird", "main.bbc"),
                              ("bbvm", "main.bbc")):
                with self.subTest(exe=exe, path=path):
                    lines = run(exe, path) if path == "main.bb" else run(exe, "--module-root", root, path)
                    self.assertEqual(lines[1:-1], [
                        "7 false [0, 255] a b;*", "0", "90000 90000", "true", "TestEnvError",
                        "ownership checked", "spawn checked", "TestEnvError",
                    ])
                    for temporary in (lines[0], lines[-1]):
                        self.assertTrue(Path(temporary).is_absolute())
                        self.assertFalse(Path(temporary).exists(), temporary)
                    self.assertEqual(sentinel.read_text(), "untouched")


    def test_binary_fixture_helpers(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            shutil.copytree(BUILD / "packages/testenv", root / "testenv")
            shutil.copyfile(BUILD / "packages/testlib.bb", root / "testlib.bb")
            shutil.copyfile(ROOT / "tests/testlib/binary.bb", root / "main.bb")
            result = subprocess.run([BUILD / "bluebird", "main.bb"], cwd=root, text=True,
                                    capture_output=True, timeout=10)
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertEqual(result.stdout, "binary fixtures passed\n")


if __name__ == "__main__":
    unittest.main()
