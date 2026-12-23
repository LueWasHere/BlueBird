"""Keep runnable programmer documentation in sync with both launchers."""
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
DOCS = ROOT / "docs"
BLUEBIRD = ROOT / "build/bluebird"
BBVM = ROOT / "build/bbvm"
SOURCE = re.compile(r"^```bluebird\n(.*?)^```$", re.M | re.S | re.I)
OUTPUT = re.compile(r"\s*\*\*Output\*\*\s*```text\n(.*?)^```$", re.M | re.S)


def pages():
    yield ROOT / "README.md"
    yield ROOT / "bluebird/std/README.md"
    yield DOCS / "README.md"
    yield DOCS / "extensions/abi.md"
    for section in ("getting-started", "tutorial", "language", "builtins", "stdlib", "cli"):
        yield from sorted((DOCS / section).rglob("*.md"))


class Documentation(unittest.TestCase):
    def invoke(self, cwd, *args, expected=None):
        result = subprocess.run(args, cwd=cwd, capture_output=True, timeout=15)
        self.assertEqual(result.returncode, 0, result.stderr.decode(errors="replace"))
        if expected is not None:
            self.assertEqual(result.stdout, expected.encode())

    def example(self, code, output, compiled):
        with tempfile.TemporaryDirectory() as tmp:
            cwd = Path(tmp)
            (cwd / "main.bb").write_text(code, encoding="utf-8")
            if "from geometry import" in code:
                shutil.copy(ROOT / "bluebird/examples/modules/geometry.bb", cwd)
            if compiled:
                self.invoke(cwd, BLUEBIRD, "build", "main.bb")
                self.invoke(cwd, BBVM, "main.bbc", expected=output)
            else:
                self.invoke(cwd, BLUEBIRD, "main.bb", expected=output)

    def test_examples(self):
        count = 0
        for page in pages():
            text = page.read_text(encoding="utf-8")
            for block in SOURCE.finditer(text):
                count += 1
                line = text.count("\n", 0, block.start()) + 1
                with self.subTest(page=str(page.relative_to(ROOT)), line=line):
                    output = OUTPUT.match(text, block.end())
                    self.assertIsNotNone(output, "missing expected output")
                    for compiled in (False, True):
                        with self.subTest(compiled=compiled):
                            self.example(block[1], output[1], compiled)
        self.assertGreater(count, 0)
        print(f"{count} documentation examples in source and bytecode modes")

    def test_sdk_sources(self):
        # The SDK suite builds this mixed module with a real C provider.
        page = (DOCS / "extensions/README.md").read_text()
        root = ROOT / "bluebird/examples/vector"
        sources = ["main.bb", "vector/vector.bbi", "vector/vector.bb"]
        self.assertEqual(SOURCE.findall(page), [(root / name).read_text() for name in sources])

    def test_library_signatures(self):
        index = (DOCS / "stdlib/README.md").read_text()
        for module in sorted((ROOT / "bluebird/std").glob("*.bb")):
            page = DOCS / "stdlib" / (module.stem + ".md")
            reference = page.read_text()
            for signature in re.findall(r"^pub fn (.+)$", module.read_text(), re.M):
                name = signature.split("(")[0]
                with self.subTest(module=module.name, function=name):
                    self.assertIn(f"({page.name}#{name})", index)
                    self.assertIn(f"## {name}\n\n`{signature}`", reference)
                    section = reference.split(f"## {name}\n", 1)[1].split("\n## ", 1)[0]
                    self.assertRegex(section, SOURCE)

    def test_local_links(self):
        for page in pages():
            prose = re.sub(r"`[^`]*`", "", page.read_text())
            for target in re.findall(r"\]\(([^) ]+)\)", prose):
                if "://" in target or target.startswith("#"):
                    continue
                path = page.parent / target.split("#")[0]
                with self.subTest(page=page.name, target=target):
                    self.assertTrue(path.exists(), str(path))


if __name__ == "__main__":
    unittest.main()
