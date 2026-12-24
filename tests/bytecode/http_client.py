"""Exercise the HTTP client against a local scripted TCP peer."""
from pathlib import Path
import shutil
import socket
import subprocess
import tempfile
import threading
import unittest

ROOT = Path(__file__).resolve().parents[2]
BUILD = ROOT / "build"


class Client(unittest.TestCase):
    def exercise(self, verb, target, payload, reply, expected, wire=None):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            for name in ("http.bb", "http_client.bb"):
                src = ROOT / "bluebird/packages" / name
                if src.exists():
                    shutil.copyfile(src, root / name)
            shutil.copytree(ROOT / "bluebird/packages/net", root / "net")
            shutil.copyfile(BUILD / "net.so", root / "net/net.so")

            for mode in ("source", "embedded", "standalone"):
                with self.subTest(mode=mode), socket.socket() as listener:
                    listener.bind(("127.0.0.1", 0))
                    listener.listen()
                    listener.settimeout(3)
                    port = listener.getsockname()[1]
                    source = root / "main.bb"
                    source.write_text(f'''from http_client import request
try
    r = request("{verb}", "127.0.0.1", {port}, "{target}", bytes({payload}), 500)
    print(r["status"], list(r["body"]))
catch e: Error
    print(e.type)
''')
                    errors = []

                    def peer():
                        try:
                            with listener.accept()[0] as conn:
                                conn.settimeout(2)
                                wanted = wire.replace(b"PORT", str(port).encode())
                                received = b""
                                while len(received) < len(wanted):
                                    data = conn.recv(len(wanted) - len(received))
                                    if not data:
                                        break
                                    received += data
                                self.assertEqual(received, wanted)
                                for fragment in reply:
                                    conn.sendall(fragment)
                                if reply:
                                    conn.shutdown(socket.SHUT_WR)
                                self.assertEqual(conn.recv(1), b"")
                        except Exception as error:
                            errors.append(error)

                    def run(exe, *args):
                        p = subprocess.run([BUILD / exe, *args], cwd=root,
                                           capture_output=True, text=True, timeout=6)
                        self.assertEqual(p.returncode, 0, p.stderr)
                        self.assertEqual(p.stderr, "")
                        return p.stdout

                    thread = threading.Thread(target=peer) if wire else None
                    if mode != "source":
                        run("bluebird", "build", source, "--strip", "--release")
                    if thread:
                        thread.start()
                    try:
                        if mode == "source":
                            output = run("bluebird", source)
                        else:
                            output = run("bbvm" if mode == "standalone" else "bluebird",
                                         "--module-root", root, root / "main.bbc")
                        self.assertEqual(output, expected)
                    finally:
                        if thread:
                            thread.join()
                    if errors:
                        raise errors[0]

    def test_fragmented_response(self):
        wire = (b"POST /test%20file?q=a%2Fb&x=? HTTP/1.1\r\nHost: 127.0.0.1:PORT\r\nConnection: close\r\n"
                b"Content-Length: 2\r\n\r\n\x00\xff")
        self.exercise("POST", "/test%20file?q=a%2Fb&x=?", "[0, 255]",
                      [b"HTTP/1.1 100 Continue\r\n\r\nHTTP/1.1 200 OK\r",
                       b"\nTransfer-Encoding: chunked\r\n\r\n2\r\n\x00", b"\xff\r\n0\r\n\r\n"],
                      "200 [0, 255]\n", wire)

    def test_timeout_cleanup(self):
        wire = b"GET / HTTP/1.1\r\nHost: 127.0.0.1:PORT\r\nConnection: close\r\nContent-Length: 0\r\n\r\n"
        self.exercise("GET", "/", "[]", [], "NetworkError\n", wire)

    def test_invalid_target(self):
        for target in ("/bad path", "/bad%q0", "/bad%", "/bad|path", "/bad#fragment"):
            with self.subTest(target=target):
                self.exercise("GET", target, "[]", [], "HTTPError\n")

    def test_truncated_response_cleanup(self):
        wire = b"GET / HTTP/1.1\r\nHost: 127.0.0.1:PORT\r\nConnection: close\r\nContent-Length: 0\r\n\r\n"
        self.exercise("GET", "/", "[]",
                      [b"HTTP/1.1 200 OK\r\nContent-Length: 3\r\n\r\nx"],
                      "HTTPError\n", wire)


if __name__ == "__main__":
    unittest.main()
