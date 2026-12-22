"""Generate large programs at test time and measure the live heap after GC."""
import os
from pathlib import Path
import re
import resource
import subprocess
from tempfile import TemporaryDirectory
import unittest


class RuntimeTests(unittest.TestCase):
    def execute(self, source, output, trace=False):
        with TemporaryDirectory() as tmp:
            path = Path(tmp) / "stress.bb"
            path.write_text(source)
            env = os.environ.copy()
            if trace:
                env["BLUEBIRD_GC_STATS"] = "1"
            result = subprocess.run(["build/bluebird", path], text=True, env=env,
                                    capture_output=True, timeout=30)
        self.assertEqual(result.returncode, 0, result.stderr[:500])
        self.assertEqual(result.stdout, output)
        if not trace:
            self.assertEqual(result.stderr, "")
        return result.stderr

    def test_independent_layouts(self):
        # Over 400 bindings, under the old token and instruction limits.
        functions = []
        for index in range(4):
            body = "".join(f"v{i} = n + {i}\n" for i in range(100))
            tail = f" + f{index-1}(n + 1)" if index else ""
            functions.append(f"fn f{index}(n) {{\n{body}return v99{tail}\n}}\n")
        self.execute("".join(functions) + "print(f3(1))", "406\n")

    def test_wide_frames(self):
        body = "".join(f"x{i} = {i}\n" for i in range(320))
        self.execute(body + "fn wide(n) {\n" + body +
                     "return n + x319\n}\nprint(wide(1), x319)", "320 319\n")

    def test_many_functions_and_parameters(self):
        names = [f"p{i}" for i in range(300)]
        args = [str(i) for i in range(300)]
        source = "".join(f"fn f{i} {{ return {i} }}\n" for i in range(300))
        source += f"fn last({', '.join(names)}) {{ return p299 }}\n"
        self.execute(source + f"print(f298(), last({', '.join(args)}))", "298 299\n")

    def test_long_expression(self):
        # A growing parser must still reject unbounded recursive tree walks.
        with TemporaryDirectory() as tmp:
            path = Path(tmp) / "deep.bb"
            path.write_text("print(" + "+".join(["1"] * 30000) + ")")
            result = subprocess.run(["build/bluebird", path], capture_output=True,
                                    text=True, timeout=10)
            self.assertEqual(result.returncode, 1)
            self.assertIn("expression too deep", result.stderr)

    def test_large_source(self):
        self.execute("#" + "a" * 1048576 + "\nprint(42)", "42\n")

    def test_large_instruction_stream(self):
        # Short input, but >16,000 instructions. Patch jumps across growth.
        statements = "x=x+1\n" * 4200
        self.execute("fn big(x) { if true {\n" + statements +
                     "} else { return 0 }\nreturn x }\nprint(big(1))", "4201\n")

    @unittest.skipIf(os.getenv("BB_SANITIZED"), "ASan reserves a large virtual address range")
    def test_memory_limit(self):
        # The real allocator must fail cleanly even when source reading succeeds.
        def cap_memory():
            cap = 64 * 1024 * 1024
            resource.setrlimit(resource.RLIMIT_AS, (cap, cap))

        with TemporaryDirectory() as tmp:
            path = Path(tmp) / "exhaust.bb"
            path.write_text("x = 0\n" + "x = x + 1\n" * 120000)
            result = subprocess.run(["build/bluebird", path], capture_output=True,
                                    text=True, timeout=10, preexec_fn=cap_memory)
            self.assertEqual(result.returncode, 1)
            self.assertIn("error: out of memory", result.stderr)

    def test_long_branch_chain(self):
        chain = "if false {}\n" + "elif false {}\n" * 10000
        self.execute(chain + "elif true { print(42) } else { print(0) }", "42\n")

    def test_large_input_diagnostic(self):
        with TemporaryDirectory() as tmp:
            path = Path(tmp) / "broken.bb"
            path.write_text("# padding\n" * 10000 + "print(missing)\n")
            r = subprocess.run(["build/bluebird", path], capture_output=True,
                               text=True, timeout=10)
            self.assertEqual(r.returncode, 1)
            self.assertIn(f"{path}:10001:7: error: undefined variable", r.stderr)

    def test_unwind_and_live_heap(self):
        source = Path("tests/stress/unwind.bb").read_text()
        trace = self.execute(source, "[alive!, alias, still here]\n", trace=True)
        live = []
        for line in trace.splitlines():
            match = re.fullmatch(r"gc live=(\d+) freed=(\d+)", line)
            self.assertIsNotNone(match, line)
            live.append(int(match[1]))
            self.assertGreater(int(match[2]), 0)
        self.assertGreaterEqual(len(live), 100)
        # After warmup, retained data must be bounded independent of iteration count.
        self.assertLess(max(live[10:]), 32768)
        self.assertLessEqual(max(live[-30:]), max(live[10:40]) + 4096)
        print(f"GC: {len(live)} collections, peak {max(live)} live bytes after sweep")


if __name__ == "__main__":
    unittest.main()
