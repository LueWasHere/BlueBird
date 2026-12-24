"""Test the BlueBird-authored test runner in all three execution modes."""
from pathlib import Path
import os
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]
BUILD = ROOT / "build"


class TestLibrary(unittest.TestCase):
    def check(self, name, expected, error=None):
        with tempfile.TemporaryDirectory() as directory:
            work = Path(directory)
            shutil.copyfile(ROOT / "tests/testlib" / f"{name}.bb", work / "main.bb")
            library = BUILD / "packages/testlib.bb"
            if library.exists():
                shutil.copyfile(library, work / "testlib.bb")

            def run(exe, *args):
                return subprocess.run([BUILD / exe, *args], cwd=work, text=True,
                                      capture_output=True, timeout=10,
                                      env={**os.environ, "BBVM_GC_STRESS": "1"})

            built = run("bluebird", "build", "main.bb", "--release", "--strip")
            self.assertEqual(built.returncode, 0, built.stderr)
            for exe, file in (("bluebird", "main.bb"), ("bluebird", "main.bbc"),
                              ("bbvm", "main.bbc")):
                with self.subTest(exe=exe, file=file):
                    result = run(exe, "--no-native", file)
                    self.assertEqual(result.returncode, int(error is not None), result.stderr)
                    self.assertEqual(result.stdout, expected)
                    if error:
                        self.assertIn(error, result.stderr)
                    else:
                        self.assertEqual(result.stderr, "")

    def test_results(self):
        self.check("cases", """PASS unit good
FAIL unit bad [TestError] broken assumption
FAIL unit bytes [TestError] different bytes
FAIL unit wrong error [TestError] expected IOError, got ValueError
FAIL unit no error [TestError] expected ValueError, got no error
FAIL unit exception [ValueError] bad input
FAIL unit escaped [TestError] A\\nB\\rC\\tD\\x1bE\\x00F\\\\G
Tests: 1 passed, 6 failed, 1 skipped
1 6 1
Tests: 0 passed, 0 failed, 8 skipped
0 0 8
PASS clean
Tests: 1 passed, 0 failed, 0 skipped
""")

    def test_failure_status(self):
        self.check("fail", """FAIL bad [TestError] expected failure
PASS good
Tests: 1 passed, 1 failed, 0 skipped
""", "test suite failed")
    def test_fixture_hooks(self):
        self.check("fixtures", """setup unit first
body unit first true
teardown unit first true
PASS unit first
setup unit setup
FAIL unit setup [setup IOError] setup failed
setup unit both
body unit both true
teardown unit both true
FAIL unit both [test TestError] body failed
FAIL unit both [teardown IOError] cleanup failed
setup unit teardown
body unit teardown true
teardown unit teardown true
FAIL unit teardown [teardown IOError] cleanup failed
setup unit later
body unit later true
teardown unit later true
PASS unit later
Tests: 2 passed, 3 failed, 1 skipped
2 3 1
""")

    def test_reference_fixture_and_failure_status(self):
        self.check("ref_fixture", """teardown 10
FAIL ref [test ValueError] body interrupted
Tests: 0 passed, 1 failed, 0 skipped
""", "test suite failed")

    def test_empty_selection_status(self):
        self.check("empty", "Tests: 0 passed, 0 failed, 1 skipped\n", "test suite failed")


if __name__ == "__main__":
    unittest.main()
