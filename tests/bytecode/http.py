"""HTTP/1.1 parser conformance in source mode and both bytecode runners."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]


class HTTP(unittest.TestCase):
    def test_messages(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            for source, destination in ((ROOT / "tests/http/cases.bb", "main.bb"),
                                        (ROOT / "bluebird/packages/http.bb", "http.bb")):
                if source.exists():
                    shutil.copyfile(source, root / destination)

            def run(exe, *args):
                result = subprocess.run([ROOT / "build" / exe, *args], cwd=root,
                                        capture_output=True, text=True, timeout=30)
                self.assertEqual(result.returncode, 0, result.stderr)
                self.assertEqual(result.stderr, "")
                return result.stdout

            run("bluebird", "build", "main.bb", "--release", "--strip")
            for exe, path in (("bluebird", "main.bb"), ("bluebird", "main.bbc"),
                              ("bbvm", "main.bbc")):
                with self.subTest(exe=exe, path=path):
                    self.assertEqual(run(exe, "--no-native", path), "HTTP cases passed\n")


if __name__ == "__main__":
    unittest.main()
