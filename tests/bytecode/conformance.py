"""Run fixture integrity checks now and the portable runner contract with --vm."""
import argparse
import json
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
        if failure is None:
            self.assertIn(p.returncode, (0, 1), info)
            failure = p.returncode == 1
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
                     "../integration/typed_errors", "../programs/nested_receiver", "global"):
            self.invoke(CLI, "build", HERE / (stem + ".bb"), "-o", src)
            listing = self.invoke(CLI, "disasm", src, stdout=None).stdout
            names.update(re.findall(rb"^    ([A-Z_]+)\b", listing, re.M))
        expected = b"""NOP RET_NONE RET RET_REF RESET MOV STORE_GLOBAL LINK_GLOBAL ADD SUB MUL DIV MOD
            NEG POS ADD_DYNAMIC EQ NE LT LE GT GE NOT JMP JT JF CALL INVOKE CLASS NEW
            GET SET BASE SUPER BORROW_FIELD BORROW_RECEIVER LIST DICT INDEX PUT APPEND LEN KEYS SNAPSHOT PUT_REF APPEND_REF REF WRITE REBIND_REF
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
    record = compare = None

    def capture(self, key, result):
        if self.record or self.compare:
            self.results[key] = [result.returncode, result.stdout.hex(), result.stderr.hex()]

    def test_corpus(self):
        root = HERE.parents[1]
        fixtures = sorted((root / "tests").rglob("*.bb"))
        fixtures += sorted((root / "bluebird/examples").glob("*.bb"))
        self.assertTrue(fixtures)
        self.results = {}
        if self.record:
            self.record.mkdir()  # Never overwrite a previous run.
        for fixture in fixtures:
            with self.subTest(source=fixture):
                data = fixture.read_bytes()
                if fixture.parent.name == "readme":
                    data += f"\nprint({fixture.stem}(93))\n".encode()
                self.compare_program(data, fixture.relative_to(root).as_posix())
        if self.record:
            (self.record / "results.json").write_text(json.dumps(self.results, indent=2))
        if self.compare:
            expected = json.loads((self.compare / "results.json").read_text())
            self.assertEqual(expected.keys(), self.results.keys())
            for key in expected:
                self.assertEqual(expected[key], self.results[key], key)

    def compare_program(self, data, name=None):
        source = self.tmp / "example.bb"
        image = source.with_suffix(".bbc")
        image.unlink(missing_ok=True)
        source.write_bytes(data)
        direct = self.invoke(CLI, source.name, failure=None, stdout=None)
        if name:
            self.capture(name, direct)
        compiled = None
        self.assertFalse(image.exists())
        for flags in [(), ("--strip",), ("--release",), ("--release", "--strip")]:
            source.write_bytes(data)
            image.unlink(missing_ok=True)
            built = self.invoke(CLI, "build", source.name, *flags, failure=None)
            if compiled is None:
                compiled = built.returncode
            self.assertEqual(compiled, built.returncode)
            source.unlink()
            if built.returncode:
                self.assertFalse(image.exists())
                self.assertEqual((built.returncode, built.stderr),
                                 (direct.returncode, direct.stderr))
                continue
            if name and (self.record or self.compare):
                key = name + (".release" if "--release" in flags else "")
                key += ".strip.bbc" if "--strip" in flags else ".debug.bbc"
                path = (self.record or self.compare) / key
                if self.record:
                    path.parent.mkdir(parents=True, exist_ok=True)
                    path.write_bytes(image.read_bytes())
                else:
                    transferred = path.read_bytes()
                    self.assertEqual(image.read_bytes(), transferred, key)
                    image.write_bytes(transferred)
            for runner in (CLI, VM):
                result = self.invoke(runner, image.name, failure=bool(direct.returncode),
                                     stdout=direct.stdout)
                if name and (self.record or self.compare):
                    self.capture(key + "/" + runner.name, result)
                self.assertEqual(result.returncode, direct.returncode)
                if direct.returncode:
                    message = direct.stderr.splitlines()[0].split(b": error: ", 1)[1]
                    detail = result.stderr.splitlines()[0].split(b", pc ", 1)[1].split(b": ", 1)[1]
                    frames = re.findall(rb"^  at (.+?) \(", result.stderr, re.M)
                    self.assertTrue(frames)
                    self.assertEqual(frames, re.findall(rb"^  at (.+?) \(", direct.stderr, re.M))
                    if "--strip" not in flags:
                        detail = re.sub(rb" \[example\.bb:\d+:\d+\]$", b"", detail)
                    self.assertEqual(detail, message)
        return direct

    def test_numeric_strings(self):
        for expr, message in [
            ('Uint64(" -1")', b"out of range"),
            ('Uint64("\\t-1")', b"out of range"),
            ('int64("4x")', b"invalid numeric conversion"),
            ('int64("")', b"invalid numeric conversion"),
            ('Uint64("18446744073709551616")', b"integer overflow"),
            ('int64("-9223372036854775809")', b"integer overflow"),
        ]:
            with self.subTest(expr=expr):
                direct = self.compare_program(f"print({expr})\n".encode())
                self.assertIn(message, direct.stderr)
        self.assertEqual(self.compare_program(b'print(int64(" -1"), Uint64(" +42"))\n').stdout,
                         b"-1 42\n")

    def test_decimal_grammar(self):
        for value in ("0x1e", "0x10", "0x1.fp3", "0b101", "1_0", "1e+", ".", "1.2.3", "1 ", "+"):
            with self.subTest(value=value):
                result = self.compare_program(f'print(int64("{value}"))\n'.encode())
                self.assertIn(b"invalid numeric conversion", result.stderr)
        result = self.compare_program(
            b'print(float64(".25"), int64("+1.2e2"), float64("1."), int64(" -2E-0"))\n')
        self.assertEqual(result.stdout, b"0.25 120 1 -2\n")

    def test_commands(self):
        src = self.tmp / "entry.bb"
        src.write_text('print("ran")\n')
        self.invoke(CLI, "check", src)
        self.assertFalse(src.with_suffix(".bbc").exists())
        self.invoke(CLI, "run", src, stdout=b"ran\n")
        self.invoke(CLI, "build", src)
        self.invoke(CLI, "run", src.with_suffix(".bbc"), stdout=b"ran\n")
        src.write_text('panic "never executed"\n')
        self.invoke(CLI, "check", src)
        src.write_text("print(missing)\n")
        self.assertIn(b"undefined variable", self.invoke(CLI, "check", src, failure=True).stderr)

    def test_debug_profiles(self):
        src = self.tmp / "lib" / "sample.bb"
        src.parent.mkdir()
        src.write_text('# embed marker\nlocalName = 42\nprint(localName)\n')
        out = src.with_suffix(".bbc")

        def build(*flags, path=src):
            self.invoke(CLI, "build", path, *flags)
            self.invoke(VM, out, stdout=b"42\n")
            return self.invoke(CLI, "disasm", out, stdout=None).stdout

        normal = build()
        self.assertIn(b'lib/sample.bb', normal)
        self.assertNotIn(bytes(self.tmp), normal)
        self.assertNotIn(b"embed marker", normal)
        self.assertEqual(normal, build(path="lib/./sample.bb"))
        self.assertNotIn(b"embed marker", out.read_bytes())
        self.assertIn(bytes(src), build("--absolute-paths"))
        self.invoke(CLI, "build", HERE / "global.bb", "-o", out)
        self.assertNotIn(bytes(HERE), out.read_bytes())
        embedded = build("--embed-source")
        self.assertIn(b"source=%", embedded)
        self.assertIn(src.read_bytes(), out.read_bytes())
        unmapped = build("--no-source-map")
        self.assertIn(b".symbol ", unmapped)
        for marker in (b".file ", b".loc ", b"sample.bb"):
            self.assertNotIn(marker, unmapped)
        release = build("--release")
        self.assertIn(b".loc ", release)
        self.assertIn(b"#42", release)
        self.assertNotEqual(normal, release)
        self.assertEqual(release, build("--release"))
        self.assertIn(b"source=%", build("--release", "--embed-source"))
        self.assertNotIn(b".loc ", build("--release", "--no-source-map"))
        stripped = build("--strip", "--release")
        for marker in (b".symbol ", b".loc ", b"sample.bb", b"localName"):
            self.assertNotIn(marker, stripped)
        previous = out.read_bytes()
        for a, b in [("--strip", "--embed-source"), ("--strip", "--no-source-map"),
                     ("--no-source-map", "--embed-source"), ("--absolute-paths", "--strip"),
                     ("--absolute-paths", "--no-source-map")]:
            for flags in [(a, b), (b, a)]:
                self.invoke(CLI, "build", src, *flags, failure=True)
                self.assertEqual(out.read_bytes(), previous)

    def test_escaped_catch_trace(self):
        src = self.tmp / "escaped.bb"
        code = (HERE.parent / "rejects/escaped_catch_trace.bb").read_bytes()
        env = {**os.environ, "BBVM_GC_STRESS": "1"}
        for flags in [(), ("--strip",)]:
            src.write_bytes(code)
            self.invoke(CLI, "build", src, *flags)
            src.unlink()
            for runner in (CLI, VM):
                result = self.invoke(runner, src.with_suffix(".bbc"), failure=True, env=env)
                self.assertIn(b"uncaught throw: first (ValueError)", result.stderr)
                self.assertEqual(re.findall(rb"^  at (\S+) ", result.stderr, re.M),
                                 [b"first", b"<entry>"])

    def test_saved_error(self):
        src = self.tmp / "saved.bb"
        code = (HERE.parent / "rejects/delayed_rethrow.bb").read_bytes()
        env = {**os.environ, "BBVM_GC_STRESS": "1"}
        for expr, chain in [(b"e", [b"Box.leaf", b"capture", b"<entry>"]),
                            (b"ValueError(e.message)", [b"raise_again", b"<entry>"])]:
            src.write_bytes(code.replace(b"throw e }", b"throw " + expr + b" }"))
            self.invoke(CLI, "build", src)
            src.unlink()
            for runner in (CLI, VM):
                result = self.invoke(runner, src.with_suffix(".bbc"), failure=True, env=env)
                self.assertIn(b"uncaught throw: oops 42 (ValueError)", result.stderr)
                self.assertEqual(re.findall(rb"^  at (\S+) ", result.stderr, re.M), chain)

    def test_stack_traces(self):
        env = {**os.environ, "BBVM_GC_STRESS": "1"}
        src = self.tmp / "trace.bb"
        for fault in ('throw ValueError("oops")', 'panic "oops"', 'print(1 / 0)'):
            code = (f"fn leaf() {{ {fault} }}\n"
                    "fn middle() { try { leaf() } catch e { throw e } }\nmiddle()\n")
            for flags in [(), ("--strip",), ("--no-source-map",), ("--release",)]:
                with self.subTest(fault=fault, flags=flags):
                    src.write_text(code)
                    direct = self.invoke(CLI, src, failure=True, env=env)
                    self.invoke(CLI, "build", src, *flags)
                    src.unlink()
                    for runner in (CLI, VM):
                        file = self.invoke(runner, src.with_suffix(".bbc"), failure=True, env=env)
                        for result in (direct, file):
                            frames = re.findall(rb"^  at (\S+) \((.*)\)$", result.stderr, re.M)
                            self.assertEqual([name for name, _ in frames], [b"leaf", b"middle", b"<entry>"])
                            for line, (_, site) in enumerate(frames, 1):
                                self.assertRegex(site, rb"pc [0-9]+$")
                                mapped = result is direct or flags in [(), ("--release",)]
                                self.assertEqual(f"trace.bb:{line}:".encode() in site, mapped)
                            if (result is direct or flags in [(), ("--release",)]) and fault.startswith("throw"):
                                self.assertIn(b"trace.bb:1:13", result.stderr)
        src.write_text("fn recurse() { recurse() }\nrecurse()\n")
        failure = self.invoke(CLI, src, failure=True)
        self.assertEqual(failure.stderr.count(b"  at "), 4096)
        self.assertIn(b"  at <entry>", failure.stderr)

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
                    direct = self.invoke(CLI, src, failure=True)
                    self.assertIn(b"fault.bb:2:7:", direct.stderr)
                    self.invoke(CLI, "build", src, *flags)
                    src.unlink()
                    for runner in (CLI, VM):
                        p = self.invoke(runner, src.with_suffix(".bbc"), failure=True)
                        self.assertEqual(b"fault.bb:2:7" in p.stderr, not flags)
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
    snapshots = parser.add_mutually_exclusive_group()
    snapshots.add_argument("--record", type=Path, help="save corpus images and results to a new directory")
    snapshots.add_argument("--compare", type=Path, help="verify and execute a recorded corpus")
    args = parser.parse_args()
    if (args.record or args.compare) and not args.vm:
        parser.error("corpus snapshots require --vm")
    Portable.record, Portable.compare = args.record, args.compare
    print(f"{len(GOOD)} valid and {len(BAD)} malformed vectors, {len(list(execution()))} execution cases, {len(list(heap_cases()))} heap cases", flush=True)
    if args.vm and not VM.is_file():
        parser.error("build/bbvm is required for Phase 3 execution tests")
    suite = unittest.TestSuite(unittest.defaultTestLoader.loadTestsFromTestCase(cls)
                               for cls in ([Portable] if args.vm else [Integrity, Runners, Listings]))
    raise SystemExit(not unittest.TextTestRunner().run(suite).wasSuccessful())
