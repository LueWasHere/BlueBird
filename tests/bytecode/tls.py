"""Verify TLS trust and HTTPS over loopback with a temporary certificate."""
from pathlib import Path
import shutil
import socket
import ssl
import subprocess
import tempfile
import threading
import unittest

BUILD = Path(__file__).resolve().parents[2] / "build"


class TLS(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.temp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(cls.temp.cleanup)
        cls.root = Path(cls.temp.name)
        subprocess.run(["openssl", "req", "-x509", "-newkey", "rsa:2048", "-nodes",
                        "-days", "2", "-subj", "/CN=localhost",
                        "-addext", "subjectAltName=DNS:localhost",
                        "-keyout", "key.pem", "-out", "ca.pem"],
                       cwd=cls.root, check=True, capture_output=True, timeout=15)
        shutil.copytree(BUILD / "packages/net", cls.root / "net")
        for name in ("http.bb", "http_client.bb"):
            shutil.copyfile(BUILD / "packages" / name, cls.root / name)
        cls.context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
        cls.context.minimum_version = ssl.TLSVersion.TLSv1_2
        cls.context.load_cert_chain(cls.root / "ca.pem", cls.root / "key.pem")

    def exchange(self, host, trust, accepted, abrupt=False):
        for mode in ("source", "embedded", "standalone"):
            with self.subTest(mode=mode), socket.socket() as listener:
                listener.bind(("127.0.0.1", 0))
                listener.listen()
                listener.settimeout(5)
                port = listener.getsockname()[1]
                (self.root / "main.bb").write_text(f'''from http_client import request_tls
try
    result = request_tls("GET", "{host}", {port}, "/", bytes([]), "{trust}", 1500)
    print(result["status"], list(result["body"]))
catch e: NetworkError
    print(e.type)
''')

                def run(exe, *args):
                    p = subprocess.run([BUILD / exe, *args], cwd=self.root, timeout=8,
                                       capture_output=True, text=True)
                    self.assertEqual(p.returncode, 0, p.stderr)
                    self.assertEqual(p.stderr, "")
                    return p.stdout

                if mode != "source":
                    run("bluebird", "build", "main.bb", "--release", "--strip")
                errors = []

                def serve():
                    try:
                        with listener.accept()[0] as conn:
                            conn.settimeout(4)
                            try:
                                peer = self.context.wrap_socket(conn, server_side=True)
                            except ssl.SSLError:
                                if accepted:
                                    raise
                                return
                            with peer:
                                self.assertTrue(accepted, "client accepted an invalid certificate")
                                data = b""
                                while b"\r\n\r\n" not in data:
                                    chunk = peer.recv(1024)
                                    if not chunk:
                                        break
                                    data += chunk
                                self.assertEqual(data, (
                                    f"GET / HTTP/1.1\r\nHost: localhost:{port}\r\n"
                                    "Connection: close\r\nContent-Length: 0\r\n\r\n").encode())
                                if abrupt:
                                    peer.sendall(b"HTTP/1.1 200 OK\r\n\r\npartial")
                                else:
                                    peer.sendall(b"HTTP/1.1 200 OK\r\nContent-Length: 2\r\n\r\n\x00\xff")
                    except Exception as error:
                        errors.append(error)

                thread = threading.Thread(target=serve)
                thread.start()
                try:
                    if mode == "source":
                        output = run("bluebird", "main.bb")
                    else:
                        output = run("bbvm" if mode == "standalone" else "bluebird",
                                     "--module-root", self.root, "main.bbc")
                    self.assertEqual(output, "200 [0, 255]\n" if accepted and not abrupt else "NetworkError\n")
                finally:
                    thread.join()
                if errors:
                    raise errors[0]

    def test_explicit_trust(self):
        self.exchange("localhost", "ca.pem", True)

    def test_untrusted_certificate(self):
        self.exchange("localhost", "", False)

    def test_abrupt_tls_eof_is_not_orderly_http_eof(self):
        self.exchange("localhost", "ca.pem", True, abrupt=True)

    def test_ip_mismatch(self):
        self.exchange("127.0.0.1", "ca.pem", False)


if __name__ == "__main__":
    unittest.main()
