"""Exercise the optional TCP provider on local ephemeral ports."""
from pathlib import Path
import os
import resource
import shutil
import socket
import subprocess
import tempfile
import unittest

BUILD = Path(__file__).resolve().parents[2] / "build"
IMPORTS = "".join(f"from net import {name}\n" for name in
                  ("listen", "local_port", "connect", "accept", "send", "receive", "close",
                   "resolve", "connect_host", "send_all", "receive_exact", "shutdown_write"))


def limit_descriptors():
    resource.setrlimit(resource.RLIMIT_NOFILE, (32, 32))


class Network(unittest.TestCase):
    def check(self, program, expected, descriptor_limit=False):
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
                                        preexec_fn=limit_descriptors if descriptor_limit else None,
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

    def test_udp_datagrams(self):
        self.check('''from net import udp_bind
from net import send_to
from net import receive_from
a = udp_bind("127.0.0.1", 0)
b = udp_bind("127.0.0.1", 0)
print(send_to(a, "127.0.0.1", local_port(b), bytes([0, 255, 65]), 1000))
print(send_to(a, "127.0.0.1", local_port(b), bytes([]), 1000))
packet = receive_from(b, 2, 1000)
print(list(packet["data"]), packet["truncated"], packet["address"], packet["port"] == local_port(a))
packet = receive_from(b, 2, 1000)
print(len(packet["data"]), packet["truncated"])
send_to(b, packet["address"], packet["port"], bytes([99]), 1000)
packet = receive_from(a, 2, 1000)
print(list(packet["data"]))
try { receive_from(a, 2, 0) }
catch e: NetworkError { print(e.message) }
try { receive(a, 2, 0) }
catch e: NetworkError { print(e.type) }
alias = a
close(a)
try { receive_from(alias, 2, 0) }
catch e: NetworkError { print(e.type) }
close(alias)
close(b)
''', "3\n0\n[0, 255] true 127.0.0.1 true\n0 false\n[99]\nreceive_from timed out\nNetworkError\nNetworkError\n")

    def test_round_trip(self):
        self.check('''listener = listen("127.0.0.1", 0, 4)
client = connect("127.0.0.1", local_port(listener), 1000)
server = accept(listener, 1000)
close(listener)
print(send(client, bytes([0, 255, 128, 65]), 1000))
close(client)
data = bytes([])
while len(data) < 4
    chunk = receive(server, 1, 1000)
    if len(chunk) == 0 { break }
    data = data + chunk
print(list(data), len(receive(server, 1, 1000)))
copy = server
close(copy)
close(server)
try { receive(server, 1, 0) }
catch e: NetworkError { print(e.type) }
''', "4\n[0, 255, 128, 65] 0\nNetworkError\n")

    def test_resolve(self):
        self.check('''print(resolve("127.0.0.1")[0], resolve("::1")[0])
print(len(resolve("localhost")) > 0)
for host in ["", string(bytes([108, 0, 104]))]
    try { resolve(host) }
    catch e: NetworkError { print(e.type) }
''', "127.0.0.1 ::1\ntrue\nNetworkError\nNetworkError\n")

    def test_tcp_helpers(self):
        self.check('''listener = listen("127.0.0.1", 0, 4)
client = connect_host("localhost", local_port(listener), 1000)
server = accept(listener, 1000)
print(send_all(client, bytes([0, 255, 65]), 1000))
shutdown_write(client)
shutdown_write(client)
print(list(receive_exact(server, 3, 1000)))
print(len(receive_exact(server, 0, 0)), len(receive(server, 1, 1000)))
print(send_all(server, bytes("ok"), 1000))
shutdown_write(server)
try { receive_exact(client, 3, 1000) }
catch e: NetworkError { print(e.message) }
try { send_all(client, bytes("x"), 0) }
catch e: NetworkError { print(e.message) }
close(client)
close(server)
close(listener)
''', "3\n[0, 255, 65]\n0 0\n2\nreceive_exact reached EOF after 2 bytes\nsend_all failed after 0 bytes\n")

    def test_exact_receive_timeout_progress(self):
        self.check('''listener = listen("127.0.0.1", 0, 4)
client = connect("127.0.0.1", local_port(listener), 1000)
server = accept(listener, 1000)
send_all(client, bytes([7]), 1000)
try { receive_exact(server, 2, 25) }
catch e: NetworkError { print(e.message) }
send_all(client, bytes([8]), 1000)
print(list(receive_exact(server, 1, 1000)))
close(client)
close(server)
close(listener)
''', "receive_exact timed out after 1 bytes\n[8]\n")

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

    def test_scoped_address_round_trip(self):
        try:
            with socket.socket(socket.AF_INET6, socket.SOCK_STREAM) as probe:
                probe.bind(("::1", 0))
        except OSError as error:
            self.skipTest(f"IPv6 loopback unavailable: {error}")
        self.check('''address = resolve("::1%1")[0]
listener = listen(address, 0, 4)
client = connect(address, local_port(listener), 1000)
server = accept(listener, 1000)
print(send_all(client, bytes([42]), 1000), list(receive_exact(server, 1, 1000)))
close(server)
close(client)
close(listener)
''', "1 [42]\n")

    def test_failed_connect_and_bind_cleanup(self):
        # A bound, non-listening socket reserves the port while Linux refuses
        # connection attempts. Keep it open across all three runner invocations.
        with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as reserved:
            reserved.bind(("127.0.0.1", 0))
            port = reserved.getsockname()[1]
            self.check(f'''n = 0
for i in 0..64
    try {{ connect("127.0.0.1", {port}, 1000) }}
    catch e: NetworkError {{ if e.message == "cannot connect" {{ n = n + 1 }} }}
    try {{ listen("127.0.0.1", {port}, 4) }}
    catch e: NetworkError {{ if e.message == "cannot bind or listen" {{ n = n + 1 }} }}
listener = listen("127.0.0.1", 0, 4)
print(n, local_port(listener) > 0)
close(listener)
''', "128 true\n", descriptor_limit=True)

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
