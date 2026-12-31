from harness import invoke
from loopback_harness import install_port_helper
from loopback_harness import run_client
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
peer_imports = "from net import listen\nfrom net import local_port\nfrom net import accept\n" +
    "from net import close\nfrom net import receive\nfrom net import receive_exact\n" +
    "from net import send_all\nfrom net import shutdown_write\n"
peer_body = "fn wire(path: string) -> bytes\n    f = open(path, \"rb\")\n    data: bytes = f.read_bytes(4096)\n    f.close()\n    return data\n" +
    "listener = listen(\"127.0.0.1\", 0, 4)\nport = string(local_port(listener))\nwrite_text(\"port\", port)\n" +
    "if len(counts) > 0\n    socket = accept(listener, 3000)\n    for i in 0..len(counts)\n" +
    "        if reconnect and i > 0 { \n            close(socket)\n            socket = accept(listener, 3000)\n        }\n" +
    "        prefix = string(i)\n        request = wire(prefix + \".before\") + wire(\"port\") + wire(prefix + \".after\")\n" +
    "        actual = receive_exact(socket, len(request), 2000)\n" +
    "        if actual != request { panic \"request wire differs\" }\n" +
    "        for j in 0..counts[i] { send_all(socket, wire(prefix + \".\" + string(j)), 1000) }\n" +
    "    if counts[len(counts) - 1] > 0 { shutdown_write(socket) }\n" +
    "    if len(receive(socket, 1, 2000)) != 0 { panic \"client did not close\" }\n    close(socket)\n" +
    "else\n    try\n        close(accept(listener, 800))\n        panic \"invalid " +
    "target opened a connection\"\n    catch e: NetworkError {}\nclose(listener)\n"
fn setup(name)
    fixture = temp_dir()
    root = temp_path(fixture)
    invoke(["cp", "-R", "--", "build/packages/net", root + "/net"], 0)
    invoke(["cp", "--", "bluebird/packages/http.bb", "bluebird/packages/http_client.bb", root], 0)
    install_port_helper(root)
    return fixture

fn teardown(fixture) { close_temp(fixture) }

fn replace(text, old, replacement) { return join(split(text, old), replacement) }

fn checked(args, root)
    result = run_process(args, root, 10000, 1048576)
    assert_true(not result["timed_out"], "HTTP server exchange timed out")
    assert_equal(result["exit_code"], 0, string(result["stderr"]))
    assert_equal(len(result["stderr"]), 0, string(result["stderr"]))


fn exercise_requests(fixture, exchanges, program, expected, reconnect)
    root = temp_path(fixture)
    cmd = repo + "/build/bluebird"
    counts = []
    for i in 0..len(exchanges)
        data = exchanges[i]
        prefix = root + "/" + string(i)
        write_binary_fixture(prefix + ".before", data[0])
        write_binary_fixture(prefix + ".after", data[1])
        append(counts, len(data[2]))
        for j in 0..len(data[2]) { write_binary_fixture(prefix + "." + string(j), data[2][j]) }
    write_text(root + "/peer.bb", peer_imports + "reconnect = " + string(reconnect) + "\ncounts = " + string(counts) + "\n" + peer_body)
    write_text(root + "/main.bb", "from port_helper import load_port\n" + replace(program, "PORT", "load_port()"))
    checked([cmd, "build", "main.bb", "--strip", "--release"], root)
    for args in [[cmd, "main.bb"], [cmd, "--module-root", root, "main.bbc"],
        [repo + "/build/bbvm", "--module-root", root, "main.bbc"]]
        result = run_client(root, cmd, "peer.bb", args)
        assert_true(not result["timed_out"], "HTTP client exchange timed out")
        stderr = string(result["stderr"]) + read_text(root + "/peer.stderr")
        assert_equal(result["exit_code"], 0, stderr)
        assert_equal(stderr, "", string(args))
        assert_equal(string(result["stdout"]), expected, string(args))

fn request(verb, target, payload)
    return "from http_client import request\ntry\n" +
        "    r = request(\"" + verb + "\", \"127.0.0.1\", PORT, \"" + target + "\", bytes(" + payload + "), 500)\n" +
        "    print(r[\"status\"], list(r[\"body\"]))\ncatch e: Error\n    print(e.type)\n"

fn exercise(fixture, exchanges, program, expected)
    exercise_requests(fixture, exchanges, program, expected, false)

fn options_files(fixture)
    root = temp_path(fixture)
    invoke(["cp","-R","--","build/packages/http_clock","build/packages/http_options.bb",root],0)

fn custom_request(fixture)
    options_files(fixture)
    exchanges = [[bytes("PATCH /change HTTP/1.1\r\nHost: 127.0.0.1:"),
        bytes("\r\nConnection: close\r\nX-Mode: test\r\nContent-Length: 1\r\n\r\na"),
        [bytes("HTTP/1.1 200 OK\r\nContent-Length: 0\r\n\r\n")]]]
    exercise(fixture,exchanges,"from http_options import request_options\n" +
        "r = request_options(\"PATCH\",\"127.0.0.1\",PORT,\"/change\",bytes(\"a\"),{\"X-Mode\":\"test\"},2000,0)\n" +
        "print(r[\"status\"])\n","200\n")

fn invalid_headers(fixture)
    options_files(fixture)
    exercise(fixture,[],"from http_options import request_options\n" +
        "for headers in [{\"Host\":\"other\"},{\"X-Mode\":\"a\\r\\nb\"},{\"Content-Length\":\"12\"}]\n" +
        "    try { request_options(\"GET\",\"127.0.0.1\",PORT,\"/\",bytes(\"\"),headers,500,0) }\n" +
        "    catch e: HTTPError { print(\"rejected\") }\n","rejected\nrejected\nrejected\n")

fn same_origin_redirect(fixture)
    options_files(fixture)
    suffix = bytes("\r\nConnection: close\r\nContent-Length: 0\r\n\r\n")
    exchanges = [[bytes("GET /first HTTP/1.1\r\nHost: 127.0.0.1:"), suffix,
        [bytes("HTTP/1.1 302 Found\r\nLocation: /next\r\nContent-Length: 0\r\n\r\n")]],
        [bytes("GET /next HTTP/1.1\r\nHost: 127.0.0.1:"), suffix,
        [bytes("HTTP/1.1 200 OK\r\nContent-Length: 0\r\n\r\n")]]]
    exercise_requests(fixture, exchanges, "from http_options import request_options\n" +
        "r = request_options(\"GET\",\"127.0.0.1\",PORT,\"/first\",bytes(\"\"),{},2000,1)\n" +
        "print(r[\"status\"])\n", "200\n", true)

fn restricted_redirect(fixture)
    options_files(fixture)
    exchanges = [[bytes("GET / HTTP/1.1\r\nHost: 127.0.0.1:"),
        bytes("\r\nConnection: close\r\nContent-Length: 0\r\n\r\n"),
        [bytes("HTTP/1.1 302 Found\r\nLocation: //other/\r\nContent-Length: 0\r\n\r\n")]]]
    exercise(fixture,exchanges,"from http_options import request_options\n" +
        "try { request_options(\"GET\",\"127.0.0.1\",PORT,\"/\",bytes(\"\"),{},2000,2) }\n" +
        "catch e: HTTPError { print(e.message) }\n","redirect requires a same-origin path\n")

fn fragmented_response(fixture)
    exchanges = [[bytes("POST /test%20file?q=a%2Fb&x=? HTTP/1.1\r\nHost: 127.0.0.1:"), bytes("\r\nConnection: close\r\nContent-Length: 2\r\n\r\n") +
        bytes([0, 255]), [bytes("HTTP/1.1 100 Continue\r\n\r\nHTTP/1.1 200 OK\r"), bytes("\nTransfer-Encoding: chunked\r\n\r\n2\r\n") +
        bytes([0]), bytes([255]) +
        bytes("\r\n0\r\n\r\n")]]]
    exercise(fixture, exchanges, request("POST", "/test%20file?q=a%2Fb&x=?", "[0, 255]"), "200 [0, 255]\n")

fn sequential_requests_share_one_connection(fixture)
    exchanges = [[bytes("GET /one HTTP/1.1\r\nHost: 127.0.0.1:"), bytes("\r\nContent-Length: 0\r\n\r\n"), [bytes("HTTP/1.1 200 OK\r\nContent-Length: 3\r\n\r\none")]],
        [bytes("GET /two HTTP/1.1\r\nHost: 127.0.0.1:"), bytes("\r\nContent-Length: 0\r\n\r\n"), [bytes("HTTP/1.1 200 OK\r\nConnection: keep-alive, ClOsE\r\nContent-Leng") +
        bytes("th: 3\r\n\r\ntwo")]]]
    exercise(fixture, exchanges, "from http_client import open_session\n" +
        "from http_client import request_next\n" +
        "from http_client import close_session\n" +
        "session = open_session(\"127.0.0.1\", PORT, 1000)\n" +
        "first = request_next(session, \"GET\", \"/one\", bytes([]), 1000)\n" +
        "print(first[\"status\"], first[\"reusable\"], string(first[\"body\"]))\n" +
        "second = request_next(session, \"GET\", \"/two\", bytes([]), 1000)\n" +
        "print(second[\"status\"], second[\"reusable\"], string(second[\"body\"]))\n" +
        "try { request_next(session, \"GET\", \"/three\", bytes([]), 1000) }\n" +
        "catch e: HTTPError { print(e.message) }\n" +
        "close_session(session)\n", "200 true one\n200 false two\nsession closed\n")

fn stream_fixed_length(fixture)
    exchanges = [[bytes("POST /stream HTTP/1.1\r\nHost: 127.0.0.1:"), bytes("\r\nConnection: close\r\nContent-Length: 3\r\n\r\n") +
        bytes([0, 255]) +
        bytes("A"), [bytes("HTTP/1.1 200 OK\r\nContent-Length: 1\r\n\r\n") +
        bytes([255])]]]
    exercise(fixture, exchanges, "from http_client import request_stream\n" +
        "fn produce(offset, limit)\n" +
        "    if offset == 0 { return bytes([0, 255]) }\n" +
        "    return bytes([65])\n" +
        "fn consume(chunk)\n" +
        "    print(list(chunk))\n" +
        "r = request_stream(\"POST\", \"127.0.0.1\", PORT, \"/stream\", 3, produce, consume, 1000)\n" +
        "print(r[\"status\"], r[\"received\"])\n", "[255]\n200 1\n")

fn stream_chunked_response_and_trailer(fixture)
    exchanges = [[bytes("GET / HTTP/1.1\r\nHost: 127.0.0.1:"), bytes("\r\nConnection: close\r\nContent-Length: 0\r\n\r\n"), [bytes("HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n2;part=first\r"), bytes("\n") +
        bytes([0, 255]) +
        bytes("\r\n1;next\r\nA\r\n0;done\r\nX-Done: yes\r\n\r\n")]]]
    exercise(fixture, exchanges, "from http_client import request_stream\n" +
        "fn produce(offset, limit) { return bytes([]) }\n" +
        "fn consume(chunk)\n" +
        "    for octet in chunk { print(octet) }\n" +
        "r = request_stream(\"GET\", \"127.0.0.1\", PORT, \"/\", 0, produce, consume, 1000)\n" +
        "print(r[\"received\"], r[\"trailers\"][0][1])\n", "0\n255\n65\n3 yes\n")

fn stream_truncated_response(fixture)
    exchanges = [[bytes("GET / HTTP/1.1\r\nHost: 127.0.0.1:"), bytes("\r\nConnection: close\r\nContent-Length: 0\r\n\r\n"), [bytes("HTTP/1.1 200 OK\r\nContent-Length: 2\r\n\r\nX")]]]
    exercise(fixture, exchanges, "from http_client import request_stream\n" +
        "fn produce(offset, limit) { return bytes([]) }\n" +
        "fn consume(chunk) { print(list(chunk)) }\n" +
        "try\n" +
        "    request_stream(\"GET\", \"127.0.0.1\", PORT, \"/\", 0, produce, consume, 1000)\n" +
        "catch e: HTTPError\n" +
        "    print(e.type)\n", "[88]\nHTTPError\n")

fn stream_producer_cannot_overrun_length(fixture)
    exchanges = [[bytes("POST / HTTP/1.1\r\nHost: 127.0.0.1:"), bytes("\r\nConnection: close\r\nContent-Length: 1\r\n\r\n"), []]]
    exercise(fixture, exchanges, "from http_client import request_stream\n" +
        "fn produce(offset, limit) { return bytes([1, 2]) }\n" +
        "fn consume(chunk) { print(\"unexpected\") }\n" +
        "try\n" +
        "    request_stream(\"POST\", \"127.0.0.1\", PORT, \"/\", 1, produce, consume, 1000)\n" +
        "catch e: HTTPError\n" +
        "    print(e.type)\n", "HTTPError\n")

fn timeout_cleanup(fixture)
    exchanges = [[bytes("GET / HTTP/1.1\r\nHost: 127.0.0.1:"), bytes("\r\nConnection: close\r\nContent-Length: 0\r\n\r\n"), []]]
    exercise(fixture, exchanges, request("GET", "/", "[]"), "NetworkError\n")

fn invalid_target(fixture)
    for target in ["/bad path", "/bad%q0", "/bad%", "/bad|path", "/bad#fragment"]
        exercise(fixture, [], request("GET", target, "[]"), "HTTPError\n")

fn truncated_response_cleanup(fixture)
    exchanges = [[bytes("GET / HTTP/1.1\r\nHost: 127.0.0.1:"), bytes("\r\nConnection: close\r\nContent-Length: 0\r\n\r\n"), [bytes("HTTP/1.1 200 OK\r\nContent-Length: 3\r\n\r\nx")]]]
    exercise(fixture, exchanges, request("GET", "/", "[]"), "HTTPError\n")

run_fixtures_or_fail([test_case("custom request",custom_request),
    test_case("same origin redirect", same_origin_redirect),
    test_case("invalid headers",invalid_headers),test_case("restricted redirect",restricted_redirect),
    test_case("fragmented response", fragmented_response),
    test_case("sequential requests share one connection", sequential_requests_share_one_connection),
    test_case("stream fixed length", stream_fixed_length),
    test_case("stream chunked response and trailer", stream_chunked_response_and_trailer),
    test_case("stream truncated response", stream_truncated_response),
    test_case("stream producer cannot overrun length", stream_producer_cannot_overrun_length),
    test_case("timeout cleanup", timeout_cleanup),
    test_case("invalid target", invalid_target),
    test_case("truncated response cleanup", truncated_response_cleanup)], "", setup, teardown)
