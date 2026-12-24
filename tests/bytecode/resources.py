"""Public SDK resources, ABI coexistence and independent wire checks."""
import shutil
import unittest
import dynamic
import linkage
from fixtures import words
from linkage import BUILD, vector

IMPORTS = """from box import create
from box import read_box
from box import close_box
from box import visit
from box import keep
"""


class Resources(unittest.TestCase):
    command = dynamic.Dynamic.command
    invoke = linkage.Linkage.invoke

    def setUp(self):
        dynamic.Dynamic.setUp(self)
        self.box = self.root / "box"
        shutil.copytree(BUILD.parent / "tests/extensions/box", self.box)
        shutil.copyfile(BUILD / "box.so", self.box / "box.so")
        self.config = self.box / "bluebird.toml"

    def run_all(self, code, output, events="IDSU"):
        self.src.write_text(IMPORTS + code)
        self.command("check", self.src)
        self.assertEqual(self.command(self.src, events=events), output)
        for flags in [[], ["--strip", "--release"]]:
            self.command("build", self.src, "-o", self.img, *flags)
            self.command("verify", self.img)
            listing = self.command("disasm", self.img)
            self.assertIn("resource", listing)
            self.assertIn("abi 0.2", listing)
            for vm in (False, True):
                self.assertEqual(self.command(*self.args, vm=vm, events=events), output)
                self.command("--no-native", *self.args, vm=vm, error="disabled")

    def test_bytes_during_reentrant_close(self):
        self.run_all('''fn shutdown(item: resource)
    data: bytes = bytes([0, read_box(item), 255])
    f = open("data", "w+b")
    f.write(data)
    close_box(item)
    f.seek(0)
    print(data == f.read_bytes())
    f.close()
r: resource = create(42)
items = [r, bytes([255, 0])]
print(visit(items[0], shutdown))
print(list(items[1]))
''', "true\n42\n[255, 0]\n")

    def test_bytes_and_resource_references(self):
        self.run_all('''fn swap(x: ref bytes, r: ref resource)
    @x = bytes([read_box(r)])
    @r = create(99)
r: resource = create(41)
b: bytes = bytes([])
alias_b = ref b
alias_r = ref r
swap(alias_b, alias_r)
print(list(b), read_box(r))
''', "[41] 99\n", "IDDSU")

    def test_alias_and_reentrant_close(self):
        self.run_all("""fn shutdown(item: resource) { close_box(item) }
fn identity(x: resource) -> resource { return x }
maker = create
r: resource = identity(maker(42))
copies = [r]
print(read_box(copies[0]))
print(visit(r, shutdown))
close_box(copies[0])
try { read_box(r) }
catch e: ClosedError { print(e.message) }
""", "42\n42\nclosed\n")

    def test_resource_reference(self):
        self.run_all("""fn replace(item: ref resource)
    @item = create(99)
r: resource = create(7)
old = r
alias = ref r
replace(alias)
print(read_box(old), read_box(r))
close_box(old)
close_box(r)
""", "7 99\n", "IDDSU")

    def test_callback_throw(self):
        self.run_all("""fn stop(item: resource)
    close_box(item)
    throw ClosedError("stopped")
try { visit(create(1), stop) }
catch e: ClosedError { print(e.message) }
""", "stopped\n")

    def test_wrong_value(self):
        self.src.write_text(IMPORTS + 'read_box(123)')
        self.command(self.src, error="type", events="ISU")

    def test_retained_at_shutdown(self):
        self.run_all("keep(create(7))", "")

    def test_legacy_and_new_provider(self):
        self.run_all("""from sample import twice
r = create(twice(21))
print(read_box(r))
close_box(r)
""", "42\n", "ILIDSSUU")

    def test_wrong_abi(self):
        self.src.write_text(IMPORTS + "keep(create(1))")
        self.command("build", self.src, "-o", self.img)
        self.config.write_text(self.config.read_text().replace('abi = "0.2"', 'abi = "0.1"'))
        self.command(*self.args, vm=True, error="ABI")
        self.command("check", self.src, error="ABI")
        self.command("sdk", "generate", self.box, error="ABI")

    def test_mixed_interface(self):
        self.config.write_text(self.config.read_text().replace("[native]", 'source = "box.bb"\n[native]'))
        body = "pub fn pass_box(item: resource) -> resource"
        interface = self.box / "box.bbi"
        interface.write_text(interface.read_text() + body + "\n")
        (self.box / "box.bb").write_text(body + " { return item }\n")
        self.run_all("""from box import pass_box
r = pass_box(create(12))
print(r, read_box(r))
close_box(r)
""", "<resource> 12\n")

    def test_wrong_entry_point(self):
        shutil.copyfile(BUILD / "sample.so", self.box / "box.so")
        self.src.write_text(IMPORTS + "keep(create(1))")
        self.command(self.src, error="bb_module_init_v2", events="LU")

    def test_wire(self):
        v2 = words(1, 1, 2, 2 << 16)
        good = words(1, 0, 25, 0)
        self.img.write_bytes(vector(sig=good, module=v2))
        self.command("verify", self.img)
        param = words(1, 1, 3, 25, 0, 5, 0)
        for bad in [vector(sig=good), vector(sig=param), vector(sig=words(1, 0, 24, 0), module=v2),
                    vector(sig=good, module=words(1, 1, 2, 3 << 16))]:
            self.img.write_bytes(bad)
            self.command("verify", self.img, error="")


if __name__ == "__main__":
    unittest.main()
