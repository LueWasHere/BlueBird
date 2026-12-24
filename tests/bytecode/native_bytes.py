"""Exercise packed bytes across the public native provider boundary."""
import shutil
import unittest
import dynamic
from linkage import BUILD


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

    def test_older_abi(self):
        manifest = self.packet / "bluebird.toml"
        for minor in (1, 2):
            manifest.write_text(manifest.read_text().replace("0.3", f"0.{minor}"))
            self.command("check", self.src, error="requires ABI 0.3")
            manifest.write_text(manifest.read_text().replace(f'abi = "0.{minor}"', 'abi = "0.3"'))


if __name__ == "__main__":
    unittest.main()
