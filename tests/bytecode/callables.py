"""Independent BBVM 0.2 fixtures and named function value conformance."""
import os
from pathlib import Path
from struct import pack
import subprocess
import tempfile
import unittest

from fixtures import ABSENT, NONE, PRINT, RET, image, words

BUILD = Path(__file__).resolve().parents[2] / "build"
TABLES = [(i, 1, words(0)) for i in range(9, 12)]


def load(target=1, kind=0, mode=0):
    return bytes([0xb0, mode]) + words(0, kind, target)


def call(dest=0, source=0, count=0, mode=0, base=0):
    return bytes([0xb1, mode]) + words(dest, source, base) + pack("<H", count)


def fixture(main, *, tables=TABLES, result=5, slot=0, flags=0, minor=2, arity=0, slots=1, handlers=()):
    body = RET if result == NONE else bytes([2, 3]) + words(42)
    funcs = words(2, 0, ABSENT, 0, slots, NONE, 0, 0, len(main), slot, flags)
    funcs += words(0, 0) * (slots - 1)
    funcs += words(1, ABSENT, arity << 16, arity, result, 0, len(main), len(body)) + words(0, 0) * arity
    data = image(main, handlers, second=body, tables={4: funcs}, extra=tables)
    return data[:6] + pack("<H", minor) + data[8:]


class Functions(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        self.src = self.root / "app.bb"
        self.img = self.root / "app.bbc"

    def invoke(self, *args, vm=False, error=None):
        p = subprocess.run([BUILD / ("bbvm" if vm else "bluebird"), *args],
                           capture_output=True, text=True, timeout=10,
                           env={**os.environ, "BBVM_GC_STRESS": "1"})
        self.assertEqual(p.returncode, int(error is not None), p.stderr)
        if error:
            self.assertIn(error, p.stderr)
        return p.stdout

    def test_handwritten(self):
        self.img.write_bytes(fixture(load() + call() + PRINT + RET))
        self.invoke("verify", self.img)
        self.assertEqual(self.invoke(self.img, vm=True), "42\n")
        self.img.write_bytes(fixture(load() + call(ABSENT) + RET, slot=20, result=NONE))
        self.assertEqual(self.invoke(self.img), "")

    def test_large_function_branch_and_handler(self):
        # This function exceeds the optional instruction cache's budget.
        jump = bytes([0x40, 0]) + words(900006)
        throw = bytes([0x91, 2]) + words(0)
        main = jump + bytes(900000) + throw + PRINT + RET
        handler = words(0, len(jump) + 900000, len(jump) + 900000 + len(throw),
                        len(jump) + 900000 + len(throw), 18, 0)
        self.img.write_bytes(fixture(main, handlers=[handler]))
        self.invoke("verify", self.img)
        for vm in (False, True):
            self.assertEqual(self.invoke(self.img, vm=vm), "<entry>\n")

    def test_malformed(self):
        valid = load() + call() + RET
        # A throw bypasses assignment to slot 1. Only the exceptional
        # edge reaches the handler that tries to print it.
        guarded = load() + call(dest=1)
        handler = [words(0, len(load()), len(guarded), len(guarded) + len(RET), 18, 0)]
        read = bytes([0xc0, 0, 0, 0]) + words(1) + pack("<H", 1)
        bad = {
            "exception destination": fixture(guarded + RET + read + RET, slots=2, handlers=handler),
            "uninitialized argument": fixture(load() + call(ABSENT, count=1, base=1) + RET, arity=1, slots=2),
            "known integer": fixture(bytes([0x11, 12]) + words(0, 3) + call() + RET),
            "entry": fixture(load(0) + RET),
            "bad id": fixture(load(2) + RET),
            "external": fixture(load(kind=1) + RET),
            "kind": fixture(load(kind=2) + RET),
            "destination mode": fixture(load(mode=1) + RET),
            "uninitialized": fixture(call() + RET),
            "bad source": fixture(call(source=1) + RET),
            "immediate": fixture(call(mode=12) + RET),
            "window": fixture(load() + call(count=2) + RET),
            "truncated": fixture(load() + call()[:-1]),
            "legacy opcode": fixture(valid, minor=1, tables=[]),
            "legacy descriptor": fixture(RET, minor=1, tables=[], slot=20),
            "descriptor": fixture(RET, slot=21),
            "flags": fixture(RET, flags=2),
            "missing": fixture(valid, tables=TABLES[:-1]),
            "optional": fixture(valid, tables=[(9, 0, words(0)), *TABLES[1:]]),
            "nonempty": fixture(valid, tables=[(9, 1, words(1)), *TABLES[1:]]),
            "trailing": fixture(valid, tables=[*TABLES[:2], (11, 1, words(0, 0))]),
            "wrong arity": fixture(load() + call(count=1) + RET),
            "capture none": fixture(valid, result=NONE),
        }
        for label, data in bad.items():
            with self.subTest(label=label):
                self.img.write_bytes(data)
                self.invoke("verify", self.img, error="BBVM")

    def check_program(self, text, expected, error=None):
        self.src.write_text(text)
        self.assertEqual(self.invoke(self.src, error=error), expected)
        for options in [(), ("--strip",), ("--embed-source",)]:
            self.invoke("build", self.src, *options)
            data = self.img.read_bytes()
            self.assertEqual(data[4:8], pack("<HH", 0, 2))
            self.invoke("build", self.src, *options)
            self.assertEqual(data, self.img.read_bytes())
            self.invoke("verify", self.img)
            self.assertIn("BBVM 0.2", self.invoke("inspect", self.img))
            asm = self.invoke("disasm", self.img)
            for token in [".bbvm 0.2", "LOAD_FUNCTION", "CALL_INDIRECT"]:
                self.assertIn(token, asm)
            for vm in (True, False):
                self.assertEqual(self.invoke(self.img, vm=vm, error=error), expected)

    def test_higher_order(self):
        self.check_program("""fn twice(x: int32) -> int32 { return x * 2 }
fn apply(op: callable, n: int32) -> int32 { return op(n) }
fn choose() -> callable { return twice }
f: callable = choose()
ops = [f, twice]
g = ops[1]
print(apply(f, 21), g(4))
fn via_global(n) { return f(n) }
print(via_global(8))
""", "42 8\n16\n")

    def test_imports(self):
        (self.root / "helper.bb").write_text("pub fn inc(x) { return x + 1 }")
        self.check_program("""from helper import inc
f = inc
g = gcd
print(f(9), g(10, 15))
""", "10 5\n")

    def test_discard_and_catch(self):
        self.check_program("""fn boom() -> none | !ValueError { throw ValueError("caught") }
fn log() -> none { print("log") }
f = log
f()
f = boom
try { f() }
catch e: ValueError { print(e.message) }
""", "log\ncaught\n")

    def test_class_and_reference(self):
        self.check_program("""class Item { fn read() { return 9 } }
Alias = Item
item = Alias()
fn make(n) { value = n; return ref value }
f = make
r = f(4)
@r = 7
print(item.read(), r)
""", "9 7\n")

    def test_collection_update_after_indirect_reference_return(self):
        self.check_program("""fn make(n) { items = [n, n + 1]; return ref items }
make_ref = make
r = make_ref(3)
append(r, 5)
@r = [9]
""", "", "expected reference")

    def test_typed_operand_error_stays_at_runtime(self):
        self.src.write_text('left: string = "left"\nprint("before")\nprint(left - 1)\n')
        error = "type mismatch or out of range"
        self.assertEqual(self.invoke(self.src, error=error), "before\n")
        self.invoke("build", self.src)
        for vm in (False, True):
            self.assertEqual(self.invoke(self.img, vm=vm, error=error), "before\n")

    def test_prepared_collection_argument_snapshot(self):
        self.check_program("""fn change(items: ref list) { @items[0] = 9; return 0 }
fn first(items: list, ignored) { return items }
items: list = [1, 2]
alias = ref items
f = first
print(f(alias, change(alias)), items)
""", "[1, 2] [9, 2]\n")

    def test_runtime_errors(self):
        for target, invocation, reason in [
            ("fn target(n) { return n }", "f()", "wrong argument count"),
            ("fn target() -> none {}", "print(f())", "none"),
            ("fn target(n: int8) { return n }", "f(200)", "out of range"),
            ("fn target() {}", "f = [1][0]\nf()", "callable"),
        ]:
            with self.subTest(reason=reason):
                self.check_program(target + "\nfn dispatch(f) {\n" + invocation +
                                   "\n}\ndispatch(target)", "", reason)

    def test_shadowed_default_does_not_load_library(self):
        self.src.write_text("""fn identity(n) { return n }
fn invoke(sum: callable) { return sum(12) }
count = 7
print(count, invoke(identity))
""")
        p = subprocess.run([BUILD / "bluebird", self.src], capture_output=True,
                           env={**os.environ, "BLUEBIRD_STDLIB": str(self.root / "missing")})
        self.assertEqual((p.returncode, p.stdout), (0, b"7 12\n"), p.stderr)

    def test_snapshot_and_recursion(self):
        self.check_program("""fn plus(n) { return n + 1 }
fn minus(n) { return n - 1 }
f = plus
fn change() { global f = minus; return 10 }
print(f(change()), f(10))
fn factorial(self: callable, n: int32)
    if n == 0 { return 1 }
    return n * self(self, n - 1)
print(factorial(factorial, 5))
""", "11 9\n120\n")

    def test_branch_targets(self):
        self.check_program("""fn one(x) { return x }
fn two(x, y) { return x + y }
fn choose(flag)
    f = two
    if flag { f = one }
    return f(42)
print(choose(true))
""", "42\n")

    def test_type_enforcement(self):
        for text in ["f: callable = 1", "fn f() {}\nx: callable = f\nx = 1",
                     "fn f() {}\nx = callable(f)", "fn f() {}\nprint(f + 1)"]:
            self.src.write_text(text)
            self.invoke(self.src, error="error:")

    def test_postfix(self):
        self.check_program("""fn add(n) { return n + 1 }
fn make() -> callable { return add }
ops = [add]
names = {"add": add}
print(make()(3), ops[0](4), names["add"](5), (add)(6))
ops[0](1)
""", "4 5 6 7\n")

    def test_legacy_class(self):
        self.src.write_text("class Item {}\nAlias = Item\nitem = Alias()")
        self.invoke("build", self.src)
        self.assertIn("BBVM 0.1", self.invoke("inspect", self.img))

    def test_example(self):
        self.src.write_bytes((BUILD.parent / "bluebird/examples/functions/apply.bb").read_bytes())
        self.assertEqual(self.invoke(self.src), "42\n10\n")

    def test_legacy(self):
        self.src.write_text("fn add(x) { return x+1 }\nprint(add(4))")
        self.invoke("build", self.src)
        self.assertIn("BBVM 0.1", self.invoke("inspect", self.img))


if __name__ == "__main__":
    unittest.main()
