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
    def exercise(self, verb, target, payload, reply, expected, wire=None, program=None):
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
                    source.write_text(program.replace('PORT', str(port)) if program else f'''from http_client import request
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
                                exchanges = wire if isinstance(wire, list) else [(wire, reply)]
                                for request, response in exchanges:
                                    wanted = request.replace(b"PORT", str(port).encode())
                                    received = b""
                                    while len(received) < len(wanted):
                                        data = conn.recv(len(wanted) - len(received))
                                        if not data:
                                            break
                                        received += data
                                    self.assertEqual(received, wanted)
                                    for fragment in response:
                                        conn.sendall(fragment)
                                if exchanges[-1][1]:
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

    def test_sequential_requests_share_one_connection(self):
        program = '''from http_client import open_session
from http_client import request_next
from http_client import close_session
session = open_session("127.0.0.1", PORT, 1000)
first = request_next(session, "GET", "/one", bytes([]), 1000)
print(first["status"], first["reusable"], string(first["body"]))
second = request_next(session, "GET", "/two", bytes([]), 1000)
print(second["status"], second["reusable"], string(second["body"]))
close_session(session)
'''
        wire = [
            (b"GET /one HTTP/1.1\r\nHost: 127.0.0.1:PORT\r\nContent-Length: 0\r\n\r\n",
             [b"HTTP/1.1 200 OK\r\nContent-Length: 3\r\n\r\none"]),
            (b"GET /two HTTP/1.1\r\nHost: 127.0.0.1:PORT\r\nContent-Length: 0\r\n\r\n",
             [b"HTTP/1.1 200 OK\r\nConnection: keep-alive, ClOsE\r\nContent-Length: 3\r\n\r\ntwo"]),
        ]
        self.exercise("GET", "/", "[]", [], "200 true one\n200 false two\n", wire, program)

    def test_stream_fixed_length(self):
        program = '''from http_client import request_stream
fn produce(offset, limit)
    if offset == 0 { return bytes([0, 255]) }
    return bytes([65])
fn consume(chunk)
    print(list(chunk))
r = request_stream("POST", "127.0.0.1", PORT, "/stream", 3, produce, consume, 1000)
print(r["status"], r["received"])
'''
        wire = (b"POST /stream HTTP/1.1\r\nHost: 127.0.0.1:PORT\r\nConnection: close\r\n"
                b"Content-Length: 3\r\n\r\n\x00\xffA")
        self.exercise("POST", "/stream", "[]",
                      [b"HTTP/1.1 200 OK\r\nContent-Length: 1\r\n\r\n\xff"],
                      "[255]\n200 1\n", wire, program)

    def test_stream_chunked_response_and_trailer(self):
        program = '''from http_client import request_stream
fn produce(offset, limit) { return bytes([]) }
fn consume(chunk)
    for octet in chunk { print(octet) }
r = request_stream("GET", "127.0.0.1", PORT, "/", 0, produce, consume, 1000)
print(r["received"], r["trailers"][0][1])
'''
        wire = b"GET / HTTP/1.1\r\nHost: 127.0.0.1:PORT\r\nConnection: close\r\nContent-Length: 0\r\n\r\n"
        self.exercise("GET", "/", "[]",
                      [b"HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n2\r",
                       b"\n\x00\xff\r\n1\r\nA\r\n0\r\nX-Done: yes\r\n\r\n"],
                      "0\n255\n65\n3 yes\n", wire, program)

    def test_stream_truncated_response(self):
        program = '''from http_client import request_stream
fn produce(offset, limit) { return bytes([]) }
fn consume(chunk) { print(list(chunk)) }
try
    request_stream("GET", "127.0.0.1", PORT, "/", 0, produce, consume, 1000)
catch e: HTTPError
    print(e.type)
'''
        wire = b"GET / HTTP/1.1\r\nHost: 127.0.0.1:PORT\r\nConnection: close\r\nContent-Length: 0\r\n\r\n"
        self.exercise("GET", "/", "[]",
                      [b"HTTP/1.1 200 OK\r\nContent-Length: 2\r\n\r\nX"],
                      "[88]\nHTTPError\n", wire, program)

    def test_stream_producer_cannot_overrun_length(self):
        program = '''from http_client import request_stream
fn produce(offset, limit) { return bytes([1, 2]) }
fn consume(chunk) { print("unexpected") }
try
    request_stream("POST", "127.0.0.1", PORT, "/", 1, produce, consume, 1000)
catch e: HTTPError
    print(e.type)
'''
        wire = b"POST / HTTP/1.1\r\nHost: 127.0.0.1:PORT\r\nConnection: close\r\nContent-Length: 1\r\n\r\n"
        self.exercise("POST", "/", "[]", [], "HTTPError\n", wire, program)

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
