"""Run a BlueBird HTTP adapter against loopback clients."""
from pathlib import Path
import shutil
import socket
import subprocess
import tempfile
import time
import unittest

ROOT = Path(__file__).resolve().parents[2]
BUILD = ROOT / "build"
PROGRAM = '''from net import listen
from net import local_port
from net import close
from http_server import serve_once

fn handler(req)
    if req["target"] == "/fail" { throw ValueError("handler failed") }
    return {"status": 200, "body": req["body"] + bytes([255])}

listener = listen("127.0.0.1", 0, 4)
write_text("port", string(local_port(listener)))
try { serve_once(listener, handler, 2000) }
catch e: ValueError { print(e.message) }
close(listener)
'''


class Server(unittest.TestCase):
    def exchange(self, fragments, expected, output="", keep_write_open=False, program=PROGRAM):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            for name in ("http.bb", "http_server.bb"):
                src = ROOT / "bluebird/packages" / name
                if src.exists():
                    shutil.copyfile(src, root / name)
            shutil.copytree(ROOT / "bluebird/packages/net", root / "net")
            shutil.copyfile(BUILD / "net.so", root / "net/net.so")
            (root / "main.bb").write_text(program)
            for mode in ("source", "embedded", "standalone"):
                with self.subTest(mode=mode):
                    portfile = root / "port"
                    portfile.unlink(missing_ok=True)
                    args = [BUILD / "bluebird", "main.bb"]
                    if mode != "source":
                        build = subprocess.run([BUILD / "bluebird", "build", "main.bb",
                                                "--release", "--strip"], cwd=root, timeout=10,
                                               text=True, capture_output=True)
                        self.assertEqual(build.returncode, 0, build.stderr)
                        exe = "bbvm" if mode == "standalone" else "bluebird"
                        args = [BUILD / exe, "--module-root", root, "main.bbc"]
                    with subprocess.Popen(args, cwd=root, stdout=subprocess.PIPE,
                                          stderr=subprocess.PIPE, text=True) as proc:
                        try:
                            deadline = time.monotonic() + 3
                            port = ""
                            while not port and proc.poll() is None and time.monotonic() < deadline:
                                if portfile.exists():
                                    port = portfile.read_text()
                                if not port:
                                    time.sleep(0.01)
                            if not port:
                                proc.kill() if proc.poll() is None else None
                                self.fail(f"listener failed to start: {proc.communicate()[1]}")
                            with socket.create_connection(("127.0.0.1", int(port)), timeout=3) as peer:
                                for fragment in fragments:
                                    peer.sendall(fragment)
                                if not keep_write_open:
                                    peer.shutdown(socket.SHUT_WR)
                                result = bytearray()
                                while chunk := peer.recv(4096):
                                    result.extend(chunk)
                            stdout, stderr = proc.communicate(timeout=4)
                            self.assertEqual(proc.returncode, 0, stderr)
                            self.assertEqual(stderr, "")
                            self.assertEqual(stdout, output)
                            self.assertEqual(result, expected)
                        finally:
                            if proc.poll() is None:
                                proc.kill()
                                proc.communicate()

    def test_binary_response(self):
        self.exchange([b"POST /echo HTTP/1.1\r", b"\nHost: local\r\nContent-Length: 2\r\n\r\n\0", b"A"],
                      b"HTTP/1.1 200 \r\nConnection: close\r\nContent-Length: 3\r\n\r\n\0A\xff")

    def test_keepalive_pipeline(self):
        program = PROGRAM.replace("import serve_once", "import serve_session")
        program = program.replace("serve_once(listener, handler, 2000)",
                                  "serve_session(listener, handler, 2000, 4)")
        self.exchange([b"POST /echo HTTP/1.1\r\nHost: local\r\nContent-Length: 1\r\n\r\nA"
                       b"GET /next HTTP/1.1\r\nHost: local\r\nConnection: keep-alive, ClOsE\r\n\r\n"],
                      b"HTTP/1.1 200 \r\nContent-Length: 2\r\n\r\nA\xff"
                      b"HTTP/1.1 200 \r\nConnection: close\r\nContent-Length: 1\r\n\r\n\xff",
                      keep_write_open=True, program=program)

    def test_stream_request_and_response(self):
        program = PROGRAM.replace("from http_server import serve_once",
                                  "from http_server import serve_stream")
        first = program.index("fn handler")
        last = program.index("listener =")
        program = program[:first] + '''fn consume(head, chunk)
    for octet in chunk { print(octet) }
fn handler(head)
    print(head["target"])
    return {"status": 200, "length": 2}
fn produce(head, offset, limit)
    if offset == 0 { return bytes([255]) }
    return bytes([65])

''' + program[last:]
        program = program.replace("serve_once(listener, handler, 2000)",
                                  "serve_stream(listener, consume, handler, produce, 2000)")
        self.exchange([b"POST /stream HTTP/1.1\r\nHost: local\r\nContent-Length: 2\r\n\r\n\0", b"B"],
                      b"HTTP/1.1 200 \r\nConnection: close\r\nContent-Length: 2\r\n\r\n\xffA",
                      "0\n66\n/stream\n", program=program)

    def test_head(self):
        self.exchange([b"HEAD / HTTP/1.1\r\nHost: local\r\n\r\n"],
                      b"HTTP/1.1 200 \r\nConnection: close\r\nContent-Length: 1\r\n\r\n")

    def test_bad_request(self):
        self.exchange([b"GET / HTTP/1.1\r\n\r\n"],
                      b"HTTP/1.1 400 \r\nConnection: close\r\nContent-Length: 0\r\n\r\n")

    def test_expect_rejected_before_body(self):
        self.exchange([b"POST /echo HTTP/1.1\r\nHost: local\r\n"
                       b"Content-Length: 2\r\nExpect: 100-continue\r\n\r\n"],
                      b"HTTP/1.1 417 \r\nConnection: close\r\nContent-Length: 0\r\n\r\n",
                      keep_write_open=True)

    def test_handler_error_closes_socket(self):
        self.exchange([b"GET /fail HTTP/1.1\r\nHost: local\r\n\r\n"], b"", "handler failed\n")


if __name__ == "__main__":
    unittest.main()
