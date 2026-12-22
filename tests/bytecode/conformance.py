"""Run fixture integrity checks now and the portable runner contract with --vm."""
import argparse
import os
from pathlib import Path
from struct import unpack_from
from subprocess import run
from tempfile import TemporaryDirectory
import unittest

from fixtures import valid, invalid, execution
from heap import cases as heap_cases, pressure

HERE = Path(__file__).resolve().parent
BIN = HERE.parents[1] / "build"
CLI = BIN / "bluebird"
VM = BIN / "bbvm"
GOOD = list(valid())
BAD = list(invalid())
SOURCES = {
    "stress": b"42\n", "print": b"42\n", "none": b"42\n",
    "escape": b"Value: 1\nValue: 2\nValue: 3\nValue: 20\n",
    "../integration/functions": b"55\n8\n7\ntrue\nfalse\ntrue\ntrue\n",
    "../integration/classes": b"animal\nMax: woof\n1 0 dog\nMax: woof\n2 Max\nMax: woof\n2\n",
    "../integration/typed_errors": b"InputError bad input\nValueError value\nError text\ngone\nlocal\n",
    "panic": None, "entry": b"2\n3\n", "global": b"11\n21 21\n[2, 3]\n",
    "conversions": (b"-128 255 32767 65535\n-2 4294967295 1 18446744073709551615\n"
                    b"false true A [1, 2]\n1.5 2 3 4\n"),
}


class Cases(unittest.TestCase):
    def invoke(self, *args, failure=False, stdout=b"", env=None):
        p = run(args, cwd=self.tmp, env=env, capture_output=True, timeout=5)
        info = (args, p.returncode, p.stdout[:200], p.stderr[:300])
        if failure:
            self.assertIn(p.returncode, range(1, 126), info)
            self.assertTrue(p.stderr.strip(), info)
            for marker in (b"Sanitizer", b"runtime error:", b"Traceback", b"Usage:"):
                self.assertNotIn(marker, p.stderr, info)
        else:
            self.assertEqual((p.returncode, p.stderr), (0, b""), info)
        if stdout is not None:
            self.assertEqual(p.stdout, stdout, info)
        return p

    def setUp(self):
        tmp = TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.tmp = Path(tmp.name)

    def execute(self, runner, path, output):
        p = self.invoke(runner, path, failure=output is None, stdout=output or b"")
        if output is None:
            self.assertIn(b"fatal sentinel", p.stderr)
            self.assertIn(b"ValueError", p.stderr)
        return p.returncode


class Integrity(Cases):
    def test_verifier(self):
        path = self.tmp / "case.bbc"
        for group, reject in [(GOOD, False), (BAD, True)]:
            for name, data in group:
                with self.subTest(vector=name):
                    path.write_bytes(data)
                    p = self.invoke(CLI, "verify", path, failure=reject)
                    if reject:
                        self.assertIn(b"BBVM: byte ", p.stderr)

    def test_vectors(self):
        vectors = GOOD + BAD
        self.assertEqual(len(dict(vectors)), len(vectors))
        self.assertEqual(len(set(data for _, data in vectors)), len(vectors))
        golden = dict(GOOD)["print"]
        self.assertEqual(len(golden), 298)
        self.assertEqual([data for name, data in BAD if name.startswith("cut-")],
                         [golden[:i] for i in range(298)])
        pinned = {"print", "global-dest", "handler-pc", "join", "none-result", "late-opcode"}
        for name in pinned:
            self.assertEqual((HERE / (name + ".bbc")).read_bytes(), dict(vectors)[name])
        for name, data in GOOD:
            with self.subTest(name=name):
                count, directory, entry, size = unpack_from("<IIIQ", data, 12)
                self.assertEqual((directory, entry, size), (32, 0, len(data)))
                pos = directory + 24 * count
                for i in range(count):
                    offset, length = unpack_from("<QQ", data, directory + 24*i + 8)
                    self.assertEqual(offset, pos)
                    pos += length
                self.assertEqual(pos, size)

    def test_source_baselines(self):
        for name, output in SOURCES.items():
            with self.subTest(name=name):
                self.execute(CLI, HERE / (name + ".bb"), output)


class Runners(Cases):
    def test_heap_pressure(self):
        path = self.tmp / "pressure.bbc"
        path.write_bytes(pressure())
        env = os.environ.copy()
        env.pop("BBVM_GC_STRESS", None)
        for runner in (CLI, VM):
            self.invoke(runner, path, stdout=b"42\n", env=env)

    def test_heap(self):
        path = self.tmp / "heap.bbc"
        for name, data, out, diagnostic in heap_cases():
            path.write_bytes(data)
            with self.subTest(vector=name):
                self.invoke(CLI, "verify", path)
                for runner in (CLI, VM):
                    p = self.invoke(runner, path, failure=bool(diagnostic), stdout=out,
                                    env={**os.environ, "BBVM_GC_STRESS": "1"})
                    if diagnostic:
                        self.assertIn(diagnostic, p.stderr)

    def test_verify_and_execute(self):
        path = self.tmp / "case.bbc"
        for group, reject in [(GOOD, False), (BAD, True)]:
            for name, data in group:
                path.write_bytes(data)
                for command in [(CLI,), (VM,)]:
                    with self.subTest(vector=name, command=command):
                        output = b"" if reject else b"42\n"
                        self.invoke(*command, path, failure=reject, stdout=output)

    def test_execution(self):
        path = self.tmp / "program.bbc"
        for name, data, out, diagnostic in execution():
            path.write_bytes(data)
            with self.subTest(vector=name):
                self.invoke(CLI, "verify", path)
                for runner in (CLI, VM):
                    p = self.invoke(runner, path, failure=bool(diagnostic), stdout=out)
                    if diagnostic:
                        self.assertIn(diagnostic, p.stderr)


class Portable(Cases):
    def test_corpus(self):
        root = HERE.parents[1]
        for directory in ("tests/programs", "tests/integration", "tests/regression",
                          "tests/readme", "bluebird/examples"):
            for fixture in sorted((root / directory).glob("*.bb")):
                if fixture.name in {"06_mutVimut.bb", "07_class_staticVinstance.bb", "typed_alias.bb"}:
                    continue  # Deliberately invalid examples.
                with self.subTest(source=fixture):
                    source = self.tmp / "example.bb"
                    data = fixture.read_bytes()
                    if directory == "tests/readme":
                        data += f"\nprint({fixture.stem}(93))\n".encode()
                    source.write_bytes(data)
                    expected = self.invoke(CLI, source, stdout=None).stdout
                    self.invoke(CLI, "build", source)
                    source.unlink()
                    for runner in (CLI, VM):
                        self.invoke(runner, source.with_suffix(".bbc"), stdout=expected)

    def test_atomic_build(self):
        src = self.tmp / "bad.bb"
        out = self.tmp / "existing.bbc"
        src.write_text("print(missing)\n")
        out.write_bytes(b"original")
        self.invoke(CLI, "build", src, "-o", out, failure=True)
        self.assertEqual(out.read_bytes(), b"original")
        src.write_text("print(1)\n")
        self.invoke(CLI, "build", src, "-o", src, failure=True)
        self.assertEqual(src.read_text(), "print(1)\n")

    def test_fault_locations(self):
        for expr in ('int8(128)', 'Uint64("-1")', 'int64("4x")', 'int64(1.0e40)',
                     'char("xx")', 'Ufloat32(-1.0)'):
            for flags in [(), ("--strip",)]:
                with self.subTest(expr=expr, flags=flags):
                    src = self.tmp / "fault.bb"
                    src.write_text(f"# invalid cast\nprint({expr})\n")
                    self.invoke(CLI, src, failure=True)
                    self.invoke(CLI, "build", src, *flags)
                    src.unlink()
                    for runner in (CLI, VM):
                        p = self.invoke(runner, src.with_suffix(".bbc"), failure=True)
                        self.assertEqual(b"fault.bb:2:1" in p.stderr, not flags)
                        self.assertIn(b"function 0, pc", p.stderr)

    def test_roundtrip(self):
        for name, output in SOURCES.items():
            for flags in [(), ("--strip",)]:
                with self.subTest(name=name, flags=flags):
                    source = self.tmp / "main.bb"
                    source.write_bytes((HERE / (name + ".bb")).read_bytes())
                    status = self.execute(CLI, source, output)
                    path = self.tmp / "main.bbc"
                    builds = []
                    for _ in range(2):
                        path.unlink(missing_ok=True)
                        self.invoke(CLI, "build", source, *flags, "-o", path, stdout=None)
                        builds.append(path.read_bytes())
                    self.assertEqual(*builds)
                    source.unlink()
                    self.invoke(CLI, "verify", path, stdout=None)
                    count, directory = unpack_from("<II", builds[0], 12)
                    ids = [unpack_from("<I", builds[0], directory + 24*i)[0]
                           for i in range(count)]
                    self.assertEqual(8 in ids, not flags)
                    for runner in (CLI, VM):
                        self.assertEqual(self.execute(runner, path, output), status)


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--vm", action="store_true")
    args = parser.parse_args()
    print(f"{len(GOOD)} valid and {len(BAD)} malformed vectors, {len(list(execution()))} execution cases, {len(list(heap_cases()))} heap cases", flush=True)
    if args.vm and not VM.is_file():
        parser.error("build/bbvm is required for Phase 3 execution tests")
    suite = unittest.TestSuite(unittest.defaultTestLoader.loadTestsFromTestCase(cls)
                               for cls in ([Portable] if args.vm else [Integrity, Runners]))
    raise SystemExit(not unittest.TextTestRunner().run(suite).wasSuccessful())
