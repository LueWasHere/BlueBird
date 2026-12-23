"""Synchronous C callbacks under forced collection in all three launch paths."""
import re
import shutil
import unittest
import dynamic
from linkage import BUILD, DECL


class Callbacks(unittest.TestCase):
    command = dynamic.Dynamic.command

    def setUp(self):
        dynamic.Dynamic.setUp(self)
        shutil.copyfile(BUILD / "callbacks.so", self.lib)
        self.manifest.write_text(dynamic.CONFIG.replace('["twice"]', '["twice", "apply", "update", "remember", "resume", "pair", "text"]'))
        self.interface.write_text(DECL + """pub fn apply(operation: callable, x: int32) -> int32
pub fn remember(operation: callable, x: ref int32) -> none
pub fn resume() -> int32
pub fn text(operation: callable) -> string
pub fn pair(operation: callable) -> int32
pub fn update(operation: callable, x: ref int32) -> none
""")

    def check(self, code, output="", error=None, events="C"):
        self.src.write_text("from sample import apply\nfrom sample import twice\n"
                            "from sample import update\n" + code)
        self.command("build", self.src, "-o", self.img)
        for args, vm in [([self.src], False), (self.args, False), (self.args, True)]:
            self.assertEqual(self.command(*args, vm=vm, error=error, events=events), output)

    def test_documented_callback(self):
        page = (BUILD.parent / "docs/extensions/runtime.md").read_text()
        signature, caller = re.findall(r"```bluebird\n(.*?)```", page, re.S)
        self.assertIn(signature, self.interface.read_text())
        self.src.write_text(caller)
        self.command("build", self.src, "-o", self.img)
        for args, vm in [([self.src], False), (self.args, True)]:
            self.assertEqual(self.command(*args, vm=vm, events="C"), "42\n")

    def test_nested(self):
        self.check("""fn inner(n: int32) -> int32 { return twice(n) }
fn middle(n: int32) -> int32 { return apply(inner, n) + 1 }
print(apply(middle, 20))
print(apply(twice, 21))
""", "41\n42\n", events="CCC")

    def test_reference(self):
        self.check("""fn change(x: ref int32) -> none { @x = twice(x) }
x: int32 = 21
r = ref x
update(change, r)
print(x)
""", "42\n")

    def test_throw(self):
        self.check("""fn broken(n) { throw ValueError("original") }
try { apply(broken, 2) }
catch e: ValueError { print(e.message) }
try { apply(twice, -1) }
catch e: Error { print(e.message) }
print(apply(twice, 3))
""", "original\nnegative\n6\n", events="CCC")

    def test_inner_handler(self):
        self.check("""fn safe(n) {
    try { return twice(n) }
    catch e: Error { return 7 }
}
print(apply(safe, -1))
""", "7\n")

    def test_trace(self):
        self.check('fn leaf(n) { throw ValueError("lost") }\napply(leaf, 2)', error="at leaf")

    def test_panic(self):
        self.check("""fn fatal(n) { panic "fatal callback" }
try { apply(fatal, 1) }
catch e: Error { print("caught") }
""", error="fatal callback")

    def test_retained(self):
        self.check("""from sample import remember
from sample import resume
fn increment(x: ref int32) -> none { @x = x + 1 }
fn setup() {
    x: int32 = 40
    r = ref x
    remember(increment, r)
}
setup()
print(resume())
""", "42\n", events="")

    def test_multiple_args(self):
        self.check("""from sample import pair
fn add(a: int32, b: int32) -> int32 { return a + b }
print(pair(add))
""", "42\n", events="")

    def test_invalid_handles(self):
        self.src.write_text("from sample import pair\nfn add(x,y) { return x+y }\npair(add)")
        self.command("build", self.src, "-o", self.img)
        self.command(*self.args, mode="invalid", error="local handle")
        self.command(*self.args, mode="noncallable", error="expected callable")

    def test_return_root(self):
        self.check("""from sample import text
fn greeting() -> string { return "callback" + " result" }
print(text(greeting))
""", "callback result\n", events="")

    def test_equivalent_bluebird_provider(self):
        program = "fn inner(x: int32) -> int32 { return twice(x) }\nprint(apply(inner, 21))"
        self.check(program, "42\n")
        self.manifest.write_text(dynamic.CONFIG.split("[native]")[0] + 'source = "sample.bb"\n')
        self.interface.write_text(DECL + "pub fn apply(operation: callable, x: int32) -> int32\n"
                                  "pub fn update(operation: callable, x: ref int32) -> none\n")
        (self.pkg / "sample.bb").write_text("""pub fn twice(x: int32) -> int32 { return x * 2 }
pub fn apply(operation: callable, x: int32) -> int32 { return operation(x) }
pub fn update(operation: callable, x: ref int32) -> none { operation(x) }
""")
        self.command("build", self.src, "-o", self.img)
        self.assertEqual(self.command(self.src), "42\n")
        self.assertEqual(self.command(self.img, vm=True), "42\n")

    def test_depth(self):
        self.check("fn loop(n) { return apply(loop, n) }\napply(loop, 1)",
                   error="native callback depth exceeded", events="C" * 64)

    def test_nested_panic(self):
        self.check("""fn fatal(n) { panic "stop here" }
fn forward(n) { return apply(fatal, n) }
apply(forward, 0)
""", error="stop here", events="CC")

    def test_signature(self):
        for fn, reason in [("zero() { return 3 }", "argument count"),
                           ("zero(x) -> none {}", "none"),
                           ("zero(x: ref int32) { return x }", "reference")]:
            self.check("fn " + fn + "\nprint(apply(zero, 1))", error=reason)


if __name__ == "__main__":
    unittest.main()
