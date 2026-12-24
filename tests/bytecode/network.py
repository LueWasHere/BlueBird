"""Exercise the optional TCP provider on local ephemeral ports."""
from pathlib import Path
import os
import shutil
import socket
import subprocess
import tempfile
import unittest

BUILD = Path(__file__).resolve().parents[2] / "build"
IMPORTS = "".join(f"from net import {name}\n" for name in
                  ("listen", "local_port", "connect", "accept", "send", "receive", "close"))


class Network(unittest.TestCase):
    def check(self, program, expected):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            package = root / "net"
            shutil.copytree(BUILD.parent / "bluebird/packages/net", package)
            shutil.copyfile(BUILD / "net.so", package / "net.so")
            source = root / "main.bb"
            binary = root / "main.bbc"
            source.write_text(IMPORTS + program)

            def run(exe, *args, status=0):
                result = subprocess.run([BUILD / exe, *args], cwd=root, timeout=10,
                                        capture_output=True, text=True,
                                        env={**os.environ, "BBVM_GC_STRESS": "1"})
                self.assertEqual(result.returncode, status, result.stderr)
                if not status:
                    self.assertEqual(result.stderr, "")
                    return result.stdout
                self.assertIn("native dependencies disabled", result.stderr)

            run("bluebird", "check", source)
            run("bluebird", "build", source, "--release", "--strip")
            run("bluebird", "verify", binary)
            self.assertEqual(run("bluebird", source), expected)
            for exe in ("bluebird", "bbvm"):
                self.assertEqual(run(exe, "--module-root", root, binary), expected)
                run(exe, "--no-native", "--module-root", root, binary, status=1)

    def test_round_trip(self):
        self.check('''listener = listen("127.0.0.1", 0, 4)
client = connect("127.0.0.1", local_port(listener), 1000)
server = accept(listener, 1000)
close(listener)
print(send(client, bytes([0, 255, 128, 65]), 1000))
close(client)
data = bytes([])
while len(data) < 4
    data = data + receive(server, 1, 1000)
print(list(data), len(receive(server, 1, 1000)))
copy = server
close(copy)
close(server)
try { receive(server, 1, 0) }
catch e: NetworkError { print(e.type) }
''', "4\n[0, 255, 128, 65] 0\nNetworkError\n")

    def test_ipv6(self):
        try:
            with socket.socket(socket.AF_INET6, socket.SOCK_STREAM) as probe:
                probe.bind(("::1", 0))
        except OSError as error:
            self.skipTest(f"IPv6 loopback unavailable: {error}")
        self.check('''listener = listen("::1", 0, 4)
client = connect("::1", local_port(listener), 1000)
server = accept(listener, 1000)
print(send(server, bytes([255]), 1000), list(receive(client, 1, 1000)))
close(client)
close(server)
close(listener)
''', "1 [255]\n")

    def test_timeouts_and_invalid_inputs(self):
        self.check('''listener = listen("127.0.0.1", 0, 4)
try { listen("127.0.0.1", local_port(listener), 4) }
catch e: NetworkError { print(e.type) }
try { accept(listener, 10) }
catch e: NetworkError { print(e.message) }
client = connect("127.0.0.1", local_port(listener), 1000)
server = accept(listener, 1000)
try { receive(server, 1, 0) }
catch e: NetworkError { print(e.message) }
try { receive(server, 0, 1000) }
catch e: NetworkError { print(e.type) }
try { connect("localhost", 80, 0) }
catch e: NetworkError { print(e.type) }
try { listen("127.0.0.1", 65536, 4) }
catch e: NetworkError { print(e.type) }
try { send(listener, bytes("x"), 0) }
catch e: NetworkError { print(e.type) }
print(send(client, bytes([]), 0))
close(client)
close(server)
close(listener)
''', "NetworkError\naccept timed out\nreceive timed out\nNetworkError\nNetworkError\nNetworkError\nNetworkError\n0\n")


if __name__ == "__main__":
    unittest.main()
