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
            shutil.copyfile(ROOT / "tests/testlib/environment.bb", root / "main.bb")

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
                    lines = run(exe, "--module-root", root, path)
                    self.assertEqual(lines[1:-1], [
                        "7 false [0, 255] a b;*", "0", "true", "TestEnvError", "TestEnvError",
                    ])
                    for temporary in (lines[0], lines[-1]):
                        self.assertTrue(Path(temporary).is_absolute())
                        self.assertFalse(Path(temporary).exists(), temporary)


if __name__ == "__main__":
    unittest.main()
