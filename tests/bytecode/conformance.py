"""Run fixture integrity checks now and the portable runner contract with --vm."""
import argparse
import os
import re
from pathlib import Path
from struct import unpack_from
from subprocess import run
from tempfile import TemporaryDirectory
import unittest

from fixtures import valid, invalid, execution, image, words, RET
from heap import cases as heap_cases, pressure

HERE = Path(__file__).resolve().parent
BIN = HERE.parents[1] / "build"
CLI = BIN / "bluebird"
VM = BIN / "bbvm"
GOOD = list(valid())
BAD = list(invalid())
SOURCES = {
    "dynamic_add": b"bluebird 7\n20\nnewnew\ncaught oops oops!\n",
    "dynamic_each": b"first\nsecond\na\nb\n10\n20\nx\ny\n",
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


class Listings(Cases):
    def test_golden(self):
        src = HERE / "print.bbc"
        summary = self.invoke(CLI, "inspect", src, stdout=None).stdout
        self.assertIn(b"BBVM 0.1", summary)
        self.assertIn(b"298 bytes", summary)
        self.assertRegex(summary, rb"CODE\s+6\s+272\s+22\s+required")
        self.assertIn(b"3 instructions", summary)
        self.invoke(CLI, "disasm", src, stdout=(HERE / "print.bba").read_bytes())

    def test_reject_before_output(self):
        src = self.tmp / "invalid.bbc"
        for name, data in BAD:
            src.write_bytes(data)
            for command in ("disasm", "inspect"):
                with self.subTest(vector=name, command=command):
                    self.invoke(CLI, command, src, failure=True)
        dest = self.tmp / "keep.bba"
        dest.write_bytes(b"original")
        self.invoke(CLI, "disasm", src, "-o", dest, failure=True)
        self.assertEqual(dest.read_bytes(), b"original")
        src.write_bytes(dict(GOOD)["print"])
        self.invoke(CLI, "disasm", src, "-o", src, failure=True)
        self.assertEqual(src.read_bytes(), dict(GOOD)["print"])

    def test_all_opcodes(self):
        names = set()
        src = self.tmp / "test.bbc"
        for name, data in GOOD + [(k, v) for k, v, *_ in [*execution(), *heap_cases()]]:
            with self.subTest(vector=name):
                src.write_bytes(data)
                listing = self.invoke(CLI, "disasm", src, stdout=None).stdout
                names.update(re.findall(rb"^    ([A-Z_]+)\b", listing, re.M))
                if name == "constant-15":
                    self.assertIn(b'"a\\x00b"', listing)
                if name == "optional":
                    self.assertIn(b"UNKNOWN", self.invoke(CLI, "inspect", src, stdout=None).stdout)
                if name == "escape":
                    self.assertIn(b"RET_REF &0", listing)
                for body in listing.split(b".function ")[1:]:
                    definitions = set(re.findall(rb"^:L(\d+)$", body, re.M))
                    for pc in re.findall(rb"J(?:MP|T|F) .*:L(\d+)", body):
                        self.assertIn(pc, definitions)
        for stem in ("dynamic_add", "dynamic_each", "../integration/classes",
                     "../integration/typed_errors", "global"):
            self.invoke(CLI, "build", HERE / (stem + ".bb"), "-o", src)
            listing = self.invoke(CLI, "disasm", src, stdout=None).stdout
            names.update(re.findall(rb"^    ([A-Z_]+)\b", listing, re.M))
        expected = b"""NOP RET_NONE RET RET_REF RESET MOV STORE_GLOBAL ADD SUB MUL DIV MOD
            NEG POS ADD_DYNAMIC EQ NE LT LE GT GE NOT JMP JT JF CALL INVOKE CLASS NEW
            GET SET BASE SUPER LIST DICT INDEX PUT APPEND LEN KEYS SNAPSHOT REF WRITE REBIND_REF
            ERROR THROW PANIC CAST FORMAT CONCAT SERVICE"""
        self.assertEqual(names, set(expected.split()))

    def test_metadata(self):
        src = self.tmp / "sample.bbc"
        dest = self.tmp / "sample.bba"
        for flags in ((), ("--strip",)):
            self.invoke(CLI, "build", HERE / "../integration/typed_errors.bb", *flags, "-o", src)
            listing = self.invoke(CLI, "disasm", src, stdout=None).stdout
            self.invoke(CLI, "disasm", src, "-o", dest)
            self.assertEqual(dest.read_bytes(), listing)
            self.assertIn(b".catch fn0", listing)
            self.assertIn(b'"InputError"', listing)
            for marker in (b".file ", b".loc ", b".symbol "):
                self.assertEqual(marker in listing, not flags)
            # Executing this program prints a message. Neither tool may run it.
            summary = self.invoke(CLI, "inspect", src, stdout=None).stdout
            self.assertNotIn(b"InputError bad input", summary)
            self.assertIn(b"debug absent" if flags else b"debug present", summary)
        src.write_bytes(image(b"\x11\x0c" + words(0, 0xffffffff) + RET))
        self.assertIn(b"MOV @0, #-1", self.invoke(CLI, "disasm", src, stdout=None).stdout)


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
                               for cls in ([Portable] if args.vm else [Integrity, Runners, Listings]))
    raise SystemExit(not unittest.TextTestRunner().run(suite).wasSuccessful())
