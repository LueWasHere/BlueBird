"""Exercise packed bytes across the public native provider boundary."""
import shutil
import unittest
import dynamic
from fixtures import RET, words
from linkage import BUILD, vector


class NativeBytes(unittest.TestCase):
    command = dynamic.Dynamic.command

    def setUp(self):
        dynamic.Dynamic.setUp(self)
        self.packet = self.root / "packet"
        shutil.copytree(BUILD.parent / "tests/extensions/packet", self.packet)
        shutil.copyfile(BUILD / "packet.so", self.packet / "packet.so")
        self.src.write_text("""from packet import make_packet
from packet import inspect_packet
from packet import empty_packet
fn churn()
    data = bytes([1, 2, 3])
    print(len(data))
packet: bytes = make_packet()
print(list(packet), len(empty_packet()))
print(inspect_packet(packet, churn))
""")

    def test_round_trip(self):
        expected = "[0, 255, 128, 65] 0\n3\n255\n"
        self.assertEqual(self.command(self.src), expected)
        for flags in ([], ["--release", "--strip"]):
            self.command("build", self.src, "-o", self.img, *flags)
            self.command("verify", self.img)
            self.assertIn("abi 0.3", self.command("disasm", self.img))
            for vm in (False, True):
                self.assertEqual(self.command(*self.args, vm=vm), expected)

    def test_invalid_native_buffers(self):
        self.src.write_text("from packet import make_packet\nmake_packet()\n")
        for mode, error in [("null-input", "missing packed bytes"),
                            ("oversize", "object too large"),
                            ("wrong-view", "type mismatch")]:
            with self.subTest(mode=mode):
                self.command(self.src, mode=mode, error=error)

    def test_wire(self):
        for minor in (1, 2, 3):
            for signature in (words(1, 0, 26, 0), words(1, 1, 3, 26, 0, 5, 0)):
                with self.subTest(minor=minor, signature=signature):
                    self.img.write_bytes(vector(sig=signature, code=RET,
                                                module=words(1, 1, 2, minor << 16)))
                    self.command("verify", self.img, error=None if minor == 3 else "requires ABI 0.3")

    def test_older_abi(self):
        manifest = self.packet / "bluebird.toml"
        for minor in (1, 2):
            manifest.write_text(manifest.read_text().replace("0.3", f"0.{minor}"))
            self.command("check", self.src, error="requires ABI 0.3")
            manifest.write_text(manifest.read_text().replace(f'abi = "0.{minor}"', 'abi = "0.3"'))


if __name__ == "__main__":
    unittest.main()
