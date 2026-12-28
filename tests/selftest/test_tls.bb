from harness import invoke
from loopback_harness import install_port_helper
from loopback_harness import run_client
from testenv import run_process
from testenv import temp_dir
from testenv import temp_path
from testenv import close_temp
from testlib import assert_equal
from testlib import assert_true
from testlib import test_case
from testlib import run_fixtures_or_fail
from std.string import trim

repo = trim(string(invoke(["pwd"], 0)["stdout"]))

fn setup(name)
    fixture = temp_dir()
    root = temp_path(fixture)
    invoke(["cp", "-R", "--", "build/packages/net", root + "/net"], 0)
    invoke(["cp", "--", "bluebird/packages/http.bb", "bluebird/packages/http_client.bb", root], 0)
    install_port_helper(root)
    cert = run_process(["openssl", "req", "-x509", "-newkey", "rsa:2048", "-nodes", "-days", "2",
        "-subj", "/CN=localhost", "-addext", "subjectAltName=DNS:localhost",
        "-keyout", "key.pem", "-out", "ca.pem"], root, 15000, 1048576)
    assert_true(not cert["timed_out"], "test certificate creation timed out")
    assert_equal(cert["exit_code"], 0, string(cert["stderr"]))
    return fixture

fn teardown(fixture) { close_temp(fixture) }

fn exchange(fixture, hostname, trust, mode, expected)
    root = temp_path(fixture)
    cmd = repo + "/build/bluebird"
    code = "from port_helper import load_port\nfrom http_client import request_tls\ntry\n" +
        "    result = request_tls(\"GET\", \"" + hostname + "\", load_port(), \"/\", bytes([]), " +
        "\"" + trust + "\", 1500)\n    print(result[\"status\"], list(result[\"body\"]))\n" +
        "catch e: NetworkError\n    print(e.type)\n"
    if mode == "retry_read"
        code = "from port_helper import load_port\nfrom net import tls_connect\n" +
            "from net import receive\nfrom net import send_all\nfrom net import close\n" +
            "s = tls_connect(\"localhost\", load_port(), \"ca.pem\", 2000)\n" +
            "try { print(receive(s, 1, 15)) }\ncatch e: NetworkError { print(e.message) }\n" +
            "send_all(s, bytes(\"Q\"), 2000)\nprint(string(receive(s, 1, 2000)))\nclose(s)\n"
    write_text(root + "/main.bb", code)
    build = run_process([cmd, "build", "main.bb", "--release", "--strip"], root, 10000, 1048576)
    assert_equal(build["exit_code"], 0, string(build["stderr"]))
    for args in [[cmd, "main.bb"], [cmd, "--module-root", root, "main.bbc"],
        [repo + "/build/bbvm", "--module-root", root, "main.bbc"]]
        result = run_client(root, repo + "/build/loopback-test-peer", mode, args)
        assert_true(not result["timed_out"], "TLS exchange timed out")
        stderr = string(result["stderr"]) + read_text(root + "/peer.stderr")
        assert_equal(result["exit_code"], 0, stderr)
        assert_equal(stderr, "", string(args))
        assert_equal(string(result["stdout"]), expected, string(args))

fn retry_read(fixture) { exchange(fixture, "localhost", "ca.pem", "retry_read", "receive timed out\nR\n") }
fn trusted(fixture) { exchange(fixture, "localhost", "ca.pem", "accept", "200 [0, 255]\n") }
fn untrusted(fixture) { exchange(fixture, "localhost", "", "reject", "NetworkError\n") }
fn abrupt(fixture) { exchange(fixture, "localhost", "ca.pem", "abrupt", "NetworkError\n") }
fn mismatch(fixture) { exchange(fixture, "127.0.0.1", "ca.pem", "reject", "NetworkError\n") }

run_fixtures_or_fail([test_case("receive after timeout", retry_read),
    test_case("explicit trust", trusted),
    test_case("untrusted certificate", untrusted),
    test_case("abrupt TLS EOF", abrupt),
    test_case("endpoint mismatch", mismatch)], "", setup, teardown)
