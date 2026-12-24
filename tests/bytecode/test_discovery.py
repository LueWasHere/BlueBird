"""Exercise file discovery and process deadlines through the public CLI."""
from pathlib import Path
import subprocess
import tempfile
import unittest

BUILD = Path(__file__).resolve().parents[2] / "build"


class Discovery(unittest.TestCase):
    def test_discovery_and_timeout(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            (root / "test_z.bb").write_text('print("last")\n')
            (root / "test_a.bb").write_text('print("first")\n')
            (root / "test_hang.bb").write_text('while true {}\n')
            (root / "test_fail.bb").write_text('panic TestError("intentional")\n')
            (root / "helper.bb").write_text('panic TestError("not a discovered test")\n')
            (root / "test_fake.bb").symlink_to(root / "helper.bb")
            (root / "test_directory.bb").mkdir()

            def run(*options):
                return subprocess.run([BUILD / "bluebird", "test", root, *options],
                                      text=True, capture_output=True, timeout=8)

            result = run("--timeout-ms", "150")
            self.assertEqual(result.returncode, 1, result.stderr)
            self.assertEqual(result.stdout.splitlines(), [
                "RUN test_a.bb", "first", "PASS test_a.bb",
                "RUN test_fail.bb", "FAIL test_fail.bb",
                "RUN test_hang.bb", "TIMEOUT test_hang.bb",
                "RUN test_z.bb", "last", "PASS test_z.bb",
                "Files: 2 passed, 1 failed, 1 timed out",
            ])
            self.assertIn("intentional", result.stderr)

            selected = run("--filter", "_z")
            self.assertEqual(selected.returncode, 0, selected.stderr)
            self.assertEqual(selected.stdout.splitlines(), [
                "RUN test_z.bb", "last", "PASS test_z.bb",
                "Files: 1 passed, 0 failed, 0 timed out",
            ])

            empty = run("--filter", "absent")
            self.assertEqual(empty.returncode, 1, empty.stderr)
            self.assertIn("no test files matched", empty.stderr)

            invalid = run("--timeout-ms", "0")
            self.assertEqual(invalid.returncode, 2, invalid.stderr)


if __name__ == "__main__":
    unittest.main()
