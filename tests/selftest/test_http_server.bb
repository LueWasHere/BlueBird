from harness import invoke
from testenv import run_process
from testenv import temp_dir
from testenv import temp_path
from testenv import close_temp
from testlib import assert_equal
from testlib import assert_true
from testlib import write_binary_fixture
from testlib import read_binary_fixture
from testlib import test_case
from testlib import run_fixtures_or_fail
from std.string import trim
from std.string import join
from std.string import split

repo = trim(string(invoke(["pwd"], 0)["stdout"]))
program = "from net import listen\n" +
        "from net import local_port\n" +
        "from net import close\n" +
        "from http_server import serve_once\n" +
        "\n" +
        "fn handler(req)\n" +
        "    if req[\"target\"] == \"/fail\" { throw ValueError(\"handler failed\") }\n" +
        "    return {\"status\": 200, \"body\": req[\"body\"] + bytes([255])}\n" +
        "\n" +
        "listener = listen(\"127.0.0.1\", 0, 4)\n" +
        "write_text(\"port\", string(local_port(listener)))\n" +
        "try { serve_once(listener, handler, 2000) }\n" +
        "catch e: ValueError { print(e.message) }\n" +
        "close(listener)\n"

# The shell only coordinates process lifetime and listener readiness. The
# peer uses raw TCP and compares the wire bytes without an HTTP parser.
supervisor = "set -eu; rm -f port; " +
    "\"$@\" >server.stdout 2>server.stderr & server=$!; " +
    "trap 'kill \"$server\" 2>/dev/null || :; wait \"$server\" 2>/dev/null || :' EXIT; " +
    "attempts=0; while ! test -s port; do kill -0 \"$server\" 2>/dev/null || exit 1; " +
    "attempts=$((attempts + 1)); test \"$attempts\" -lt 1200; sleep 0.01; done; " +
    "\"$BLUEBIRD\" peer.bb; wait \"$server\""

peer_imports = "from net import connect\nfrom net import close\nfrom net import send_all\n" +
    "from net import receive\nfrom net import shutdown_write\n"
peer = "port = 0\nfor digit in bytes(read_text(\"port\")) { port = port * 10 + digit - 48 }\n" +
    "socket = connect(\"127.0.0.1\", port, 3000)\n" +
    "for i in 0..fragment_count\n    input = open(\"request.\" + string(i), \"rb\")" +
    "\n    fragment = input.read_bytes(4096)\n    input.close()\n    send_all(socket, f" +
    "ragment, 1000)\n" +
    "if shutdown { shutdown_write(socket) }\n" +
    "wire = bytes([])\nwhile true\n    chunk = receive(socket, 4096, 3000)\n" +
    "    if len(chunk) == 0 { break }\n    wire = wire + chunk\n" +
    "close(socket)\nfile = open(\"peer.wire\", \"wb\")\nfile.write(wire)\nfile.close()\n"

fn setup(name)
    fixture = temp_dir()
    root = temp_path(fixture)
    invoke(["cp", "-R", "--", "build/packages/http_clock", root + "/http_clock"], 0)
    invoke(["cp", "-R", "--", "build/packages/net", root + "/net"], 0)
    invoke(["cp", "--", "bluebird/packages/http.bb", "bluebird/packages/http_server.bb", root], 0)
    return fixture

fn teardown(fixture) { close_temp(fixture) }

fn replace(text, old, replacement) { return join(split(text, old), replacement) }

fn checked(args, root)
    result = run_process(args, root, 25000, 1048576)
    assert_true(not result["timed_out"], "HTTP server exchange timed out")
    assert_equal(result["exit_code"], 0, string(result["stderr"]))
    assert_equal(len(result["stderr"]), 0, string(result["stderr"]))

fn exchange(fixture, fragments, expected, output, keep_write_open, source)
    root = temp_path(fixture)
    cmd = repo + "/build/bluebird"
    for i in 0..len(fragments)
        write_binary_fixture(root + "/request." + string(i), fragments[i])
    ready = "fragment_count = " + string(len(fragments)) + "\nshutdown = " + string(not keep_write_open) + "\n"
    write_text(root + "/peer.bb", peer_imports + ready + peer)
    write_text(root + "/main.bb", source)
    checked([cmd, "build", "main.bb", "--strip", "--release"], root)
    for args in [[cmd, "main.bb"], [cmd, "--module-root", root, "main.bbc"],
        [repo + "/build/bbvm", "--module-root", root, "main.bbc"]]
        command = ["env", "BLUEBIRD=" + cmd, "sh", "-c", supervisor, "http-peer"]
        for arg in args { append(command, arg) }
        checked(command, root)
        assert_equal(read_text(root + "/server.stderr"), "", string(args))
        assert_equal(read_text(root + "/server.stdout"), output, string(args))
        wire = read_binary_fixture(root + "/peer.wire", 1048576)
        assert_equal(wire, expected, string(args))

fn binary_response(fixture)
    exchange(fixture, [bytes("POST /echo HTTP/1.1\r"),
        bytes("\nHost: local\r\nContent-Length: 2\r\n\r\n") + bytes([0]),
        bytes("A")],
        bytes("HTTP/1.1 200 \r\nConnection: close\r\nContent-Length: 3\r\n\r\n") + bytes([0]) + bytes("A") + bytes([255]), "", false, program)

fn keepalive_pipeline(fixture)
    source = replace(program, "import serve_once", "import serve_session")
    source = replace(source, "serve_once(listener, handler, 2000)", "serve_session(listener, handler, 2000, 4)")
    exchange(fixture, [bytes("POST /echo HTTP/1.1\r\nHost: local\r\nContent-Length: 1\r\n\r\nAGE") +
        bytes("T /next HTTP/1.1\r\nHost: local\r\nConnection: keep-alive, ClO") +
        bytes("sE\r\n\r\n")],
        bytes("HTTP/1.1 200 \r\nContent-Length: 2\r\n\r\nA") + bytes([255]) + bytes("HTTP/1.1 200 \r\nConnection: close\r\nContent-Length: 1\r\n\r\n") + bytes([255]), "", true, source)

fn stream_request_and_response(fixture)
    source = "from net import listen\n" +
        "from net import local_port\n" +
        "from net import close\n" +
        "from http_server import serve_stream\n" +
        "\n" +
        "fn consume(head, chunk)\n" +
        "    for octet in chunk { print(octet) }\n" +
        "fn handler(head)\n" +
        "    print(head[\"target\"])\n" +
        "    return {\"status\": 200, \"length\": 2}\n" +
        "fn produce(head, offset, limit)\n" +
        "    if offset == 0 { return bytes([255]) }\n" +
        "    return bytes([65])\n" +
        "\n" +
        "listener = listen(\"127.0.0.1\", 0, 4)\n" +
        "write_text(\"port\", string(local_port(listener)))\n" +
        "try { serve_stream(listener, consume, handler, produce, 2000) }\n" +
        "catch e: ValueError { print(e.message) }\n" +
        "close(listener)\n"
    exchange(fixture, [bytes("POST /stream HTTP/1.1\r\nHost: local\r\nContent-Length: 2\r\n\r\n") + bytes([0]),
        bytes("B")],
        bytes("HTTP/1.1 200 \r\nConnection: close\r\nContent-Length: 2\r\n\r\n") + bytes([255]) + bytes("A"), "0\n66\n/stream\n", false, source)

fn head(fixture)
    exchange(fixture, [bytes("HEAD / HTTP/1.1\r\nHost: local\r\n\r\n")],
        bytes("HTTP/1.1 200 \r\nConnection: close\r\nContent-Length: 1\r\n\r\n"), "", false, program)

fn bad_request(fixture)
    exchange(fixture, [bytes("GET / HTTP/1.1\r\n\r\n")],
        bytes("HTTP/1.1 400 \r\nConnection: close\r\nContent-Length: 0\r\n\r\n"), "", false, program)

fn expect_rejected_before_body(fixture)
    exchange(fixture, [bytes("POST /echo HTTP/1.1\r\nHost: local\r\nContent-Length: 2\r\nExpect: 100-continue\r\n\r\n")],
        bytes("HTTP/1.1 417 \r\nConnection: close\r\nContent-Length: 0\r\n\r\n"), "", true, program)

fn handler_error_closes_socket(fixture)
    exchange(fixture, [bytes("GET /fail HTTP/1.1\r\nHost: local\r\n\r\n")],
        bytes([]), "handler failed\n", false, program)

run_fixtures_or_fail([test_case("binary response", binary_response),
    test_case("keepalive pipeline", keepalive_pipeline),
    test_case("stream request and response", stream_request_and_response),
    test_case("head", head),
    test_case("bad request", bad_request),
    test_case("expect rejected before body", expect_rejected_before_body),
    test_case("handler error closes socket", handler_error_closes_socket)], "", setup, teardown)
