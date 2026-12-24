"""Compile local modules and run the linked image without its sources."""
from pathlib import Path
import subprocess
import tempfile
import unittest

BUILD = Path(__file__).resolve().parents[1] / "build"


class Modules(unittest.TestCase):
    def setUp(self):
        work = tempfile.TemporaryDirectory()
        self.addCleanup(work.cleanup)
        self.root = Path(work.name)
        self.write("base", "fn hidden(x) { return x + 1 }\npub fn inc(x) { return hidden(x) }\n")

    def write(self, name, text):
        (self.root / (name + ".bb")).write_text(text)

    def invoke(self, *args, error=None, vm=False):
        exe = BUILD / ("bbvm" if vm else "bluebird")
        result = subprocess.run([exe, *args], cwd=self.root.parent, capture_output=True,
                                text=True, timeout=10)
        if error:
            self.assertEqual(result.returncode, 1, result.stderr)
            self.assertIn(error, result.stderr)
        else:
            self.assertEqual(result.returncode, 0, result.stderr)
        return result.stdout

    def test_example(self):
        app = BUILD.parent / "bluebird/examples/modules/main.bb"
        self.assertEqual(self.invoke(app), "25\n")

    def test_diamond(self):
        for name, delta in [("left", 2), ("right", 3)]:
            self.write(name, f"""from base import inc
fn hidden(x) {{ return inc(x) + {delta} }}
pub fn {name}(x)
    return hidden(x)
fn main() {{ print(999) }}
""")
        self.write("app", """from left import left
from right import right
fn hidden(x) { return x }
print(left(10) + right(10) + hidden(1))
""")
        app = self.root / "app.bb"
        self.invoke("check", app)
        self.assertEqual(self.invoke(app), "28\n")
        for mode in ("--embed-source", "--strip", "--no-source-map"):
            self.invoke("build", app, mode, "-o", self.root / (mode + ".bbc"))
        for src in self.root.glob("*.bb"):
            src.unlink()
        for image in self.root.glob("*.bbc"):
            self.assertEqual(self.invoke(image, vm=True), "28\n")

    def test_selective_imports(self):
        self.write("ops", """priv fn add(x) { return x + 1 }
pub fn step(x: int32) -> int32 { return add(x) }
pub fn twice(x) { return step(step(x)) }
""")
        app = self.root / "app.bb"
        self.write("app", "from ops import step\nfrom ops import twice\nprint(twice(step(2)))\n")
        self.assertEqual(self.invoke(app), "5\n")
        self.write("app", "from ops import step\nprint(twice(2))\n")
        self.invoke("check", app, error="undefined function")
        self.write("app", "from ops import step\nprint(step('bad'))\n")
        self.invoke(app, error="ops.bb:2")

    def test_transitive_names(self):
        self.write("middle", "from base import inc\npub fn run(x) { return inc(x) }\n")
        self.write("app", "from middle import inc\n")
        self.invoke("check", self.root / "app.bb", error="does not export")

    def test_errors(self):
        self.write("cycle", "from app import f\n")
        self.write("other", "pub fn inc(x) { return x }\n")
        self.write("side", "print(42)\n")
        for source, reason in [
            ("from missing import f", "missing module"),
            ("from cycle import f", "cyclic import"),
            ("from base import hidden", "does not export"),
            ("from base import inc\nprint(hidden(1))", "undefined function"),
            ("from base import inc\nfrom other import inc", "duplicate import"),
            ("from base import inc\nfn inc(x) { return x }", "duplicate function"),
            ("from side import x", "only declare functions"),
            ("from base import", "expected"),
        ]:
            with self.subTest(source=source):
                self.write("app", source + "\n")
                self.invoke("check", self.root / "app.bb", error=reason)

    def test_locations_and_output(self):
        self.write("app", "from base import inc\nprint(inc(1))\n")
        app = self.root / "app.bb"
        self.invoke("build", app, "-o", self.root / "base.bb", error="distinct")
        self.write("base", "pub fn inc(x) { return unknown(x) }\n")
        self.invoke("check", app, error="base.bb:1")
        self.write("base", "pub fn inc(x) { return x / 0 }\n")
        self.invoke(app, error="base.bb:1")
        self.invoke("build", app)
        self.invoke(self.root / "app.bbc", vm=True, error="base.bb:1")


if __name__ == "__main__":
    unittest.main()
