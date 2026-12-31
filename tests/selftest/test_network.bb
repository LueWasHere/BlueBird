from harness import invoke
from loopback_harness import install_port_helper
from loopback_harness import run_client
from native_harness import native_command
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
imports = "from net import listen\n" +
        "from net import local_port\n" +
        "from net import connect\n" +
        "from net import accept\n" +
        "from net import send\n" +
        "from net import receive\n" +
        "from net import close\n" +
        "from net import resolve\n" +
        "from net import connect_host\n" +
        "from net import send_all\n" +
        "from net import receive_exact\n" +
        "from net import shutdown_write\n"

fn setup(name)
    fixture = temp_dir()
    invoke(["cp", "-R", "--", "build/packages/net", temp_path(fixture) + "/net"], 0)
    return fixture

fn teardown(fixture) { close_temp(fixture) }

fn check(fixture, program, expected)
    root = temp_path(fixture)
    write_text(root + "/main.bb", imports + program)
    native_command(repo, root, "bluebird", ["check", "main.bb"], "", "", "")
    native_command(repo, root, "bluebird", ["build", "main.bb", "--release", "--strip"], "", "", "")
    native_command(repo, root, "bluebird", ["verify", "main.bbc"], "", "", "")
    native_command(repo, root, "bluebird", ["check","--deployment","--module-root", root, "main.bbc"], "", "", "")
    actual = native_command(repo, root, "bluebird", ["main.bb"], "", "", "")
    assert_equal(actual, expected, "network source output")
    for exe in ["bluebird", "bbvm"]
        actual = native_command(repo, root, exe, ["--module-root", root, "main.bbc"], "", "", "")
        assert_equal(actual, expected, "network image output")
        native_command(repo, root, exe, ["--no-native", "--module-root", root, "main.bbc"], "", "native dependencies disabled", "")

fn ipv6_available(fixture)
    probe = run_process([repo + "/build/loopback-test-peer", "ipv6-probe"], temp_path(fixture), 5000, 65536)
    assert_true(not probe["timed_out"], "IPv6 capability probe timed out")
    if probe["exit_code"] == 77
        print("SKIP unavailable IPv6 loopback")
        return false
    assert_equal(probe["exit_code"], 0, string(probe["stderr"]))
    assert_equal(len(probe["stderr"]), 0, string(probe["stderr"]))
    return true

fn udp_datagrams(fixture)
    check(fixture, "from net import udp_bind\n" +
        "from net import send_to\n" +
        "from net import receive_from\n" +
        "a = udp_bind(\"127.0.0.1\", 0)\n" +
        "b = udp_bind(\"127.0.0.1\", 0)\n" +
        "print(send_to(a, \"127.0.0.1\", local_port(b), bytes([0, 255, 65]), 1000))\n" +
        "print(send_to(a, \"127.0.0.1\", local_port(b), bytes([]), 1000))\n" +
        "packet = receive_from(b, 2, 1000)\n" +
        "print(list(packet[\"data\"]), packet[\"truncated\"], packet[\"address\"], packet[\"port\"] == local_port(a))\n" +
        "packet = receive_from(b, 2, 1000)\n" +
        "print(len(packet[\"data\"]), packet[\"truncated\"])\n" +
        "send_to(b, packet[\"address\"], packet[\"port\"], bytes([99]), 1000)\n" +
        "packet = receive_from(a, 2, 1000)\n" +
        "print(list(packet[\"data\"]))\n" +
        "try { receive_from(a, 2, 0) }\n" +
        "catch e: NetworkError { print(e.message) }\n" +
        "try { receive(a, 2, 0) }\n" +
        "catch e: NetworkError { print(e.type) }\n" +
        "alias = a\n" +
        "close(a)\n" +
        "try { receive_from(alias, 2, 0) }\n" +
        "catch e: NetworkError { print(e.type) }\n" +
        "close(alias)\n" +
        "close(b)\n", "3\n" +
        "0\n" +
        "[0, 255] true 127.0.0.1 true\n" +
        "0 false\n" +
        "[99]\n" +
        "receive_from timed out\n" +
        "NetworkError\n" +
        "NetworkError\n")

fn round_trip(fixture)
    check(fixture, "listener = listen(\"127.0.0.1\", 0, 4)\n" +
        "client = connect(\"127.0.0.1\", local_port(listener), 1000)\n" +
        "server = accept(listener, 1000)\n" +
        "close(listener)\n" +
        "print(send(client, bytes([0, 255, 128, 65]), 1000))\n" +
        "close(client)\n" +
        "data = bytes([])\n" +
        "while len(data) < 4\n" +
        "    chunk = receive(server, 1, 1000)\n" +
        "    if len(chunk) == 0 { break }\n" +
        "    data = data + chunk\n" +
        "print(list(data), len(receive(server, 1, 1000)))\n" +
        "copy = server\n" +
        "close(copy)\n" +
        "close(server)\n" +
        "try { receive(server, 1, 0) }\n" +
        "catch e: NetworkError { print(e.type) }\n", "4\n[0, 255, 128, 65] 0\nNetworkError\n")

fn resolve(fixture)
    check(fixture, "print(resolve(\"127.0.0.1\")[0], resolve(\"::1\")[0])\n" +
        "print(len(resolve(\"localhost\")) > 0)\n" +
        "for host in [\"\", string(bytes([108, 0, 104]))]\n" +
        "    try { resolve(host) }\n" +
        "    catch e: NetworkError { print(e.type) }\n", "127.0.0.1 ::1\ntrue\nNetworkError\nNetworkError\n")

fn tcp_helpers(fixture)
    check(fixture, "listener = listen(\"127.0.0.1\", 0, 4)\n" +
        "client = connect_host(\"localhost\", local_port(listener), 1000)\n" +
        "server = accept(listener, 1000)\n" +
        "print(send_all(client, bytes([0, 255, 65]), 1000))\n" +
        "shutdown_write(client)\n" +
        "shutdown_write(client)\n" +
        "print(list(receive_exact(server, 3, 1000)))\n" +
        "print(len(receive_exact(server, 0, 0)), len(receive(server, 1, 1000)))\n" +
        "print(send_all(server, bytes(\"ok\"), 1000))\n" +
        "shutdown_write(server)\n" +
        "try { receive_exact(client, 3, 1000) }\n" +
        "catch e: NetworkError { print(e.message) }\n" +
        "try { send_all(client, bytes(\"x\"), 0) }\n" +
        "catch e: NetworkError { print(e.message) }\n" +
        "close(client)\n" +
        "close(server)\n" +
        "close(listener)\n", "3\n" +
        "[0, 255, 65]\n" +
        "0 0\n" +
        "2\n" +
        "receive_exact reached EOF after 2 bytes\n" +
        "send_all failed after 0 bytes\n")

fn partial_receive(fixture)
    root = temp_path(fixture)
    invoke(["cp","-R","--","build/packages/http_clock","build/packages/net_progress.bb",root],0)
    check(fixture,"from net_progress import receive_progress\n" +
        "listener = listen(\"127.0.0.1\",0,4)\nclient = connect(\"127.0.0.1\",local_port(listener),1000)\n" +
        "server = accept(listener,1000)\nsend_all(client,bytes([7,8]),1000)\n" +
        "p = receive_progress(server,3,100)\nprint(list(p[\"data\"]),p[\"complete\"],p[\"status\"])\n" +
        "send_all(client,bytes([9]),1000)\np = receive_progress(server,1,1000)\n" +
        "print(list(p[\"data\"]),p[\"complete\"],p[\"status\"])\nshutdown_write(client)\n" +
        "print(receive_progress(server,1,1000)[\"status\"])\nclose(server)\nclose(client)\nclose(listener)\n",
        "[7, 8] false timeout\n[9] true complete\neof\n")

fn exact_receive_timeout_progress(fixture)
    check(fixture, "listener = listen(\"127.0.0.1\", 0, 4)\n" +
        "client = connect(\"127.0.0.1\", local_port(listener), 1000)\n" +
        "server = accept(listener, 1000)\n" +
        "send_all(client, bytes([7]), 1000)\n" +
        "try { receive_exact(server, 2, 25) }\n" +
        "catch e: NetworkError { print(e.message) }\n" +
        "send_all(client, bytes([8]), 1000)\n" +
        "print(list(receive_exact(server, 1, 1000)))\n" +
        "close(client)\n" +
        "close(server)\n" +
        "close(listener)\n", "receive_exact timed out after 1 bytes\n[8]\n")

fn ipv6(fixture)
    if not ipv6_available(fixture) { return }
    check(fixture, "listener = listen(\"::1\", 0, 4)\n" +
        "client = connect(\"::1\", local_port(listener), 1000)\n" +
        "server = accept(listener, 1000)\n" +
        "print(send(server, bytes([255]), 1000), list(receive(client, 1, 1000)))\n" +
        "close(client)\n" +
        "close(server)\n" +
        "close(listener)\n", "1 [255]\n")

fn scoped_address_round_trip(fixture)
    if not ipv6_available(fixture) { return }
    index = trim(string(invoke(["cat", "/sys/class/net/lo/ifindex"], 0)["stdout"]))
    check(fixture, "address = resolve(\"::1%" + index + "\")[0]\n" +
        "listener = listen(address, 0, 4)\n" +
        "client = connect(address, local_port(listener), 1000)\n" +
        "server = accept(listener, 1000)\n" +
        "print(send_all(client, bytes([42]), 1000), list(receive_exact(server, 1, 1000)))\n" +
        "close(server)\n" +
        "close(client)\n" +
        "close(listener)\n", "1 [42]\n")

fn timeouts_and_invalid_inputs(fixture)
    check(fixture, "listener = listen(\"127.0.0.1\", 0, 4)\n" +
        "try { listen(\"127.0.0.1\", local_port(listener), 4) }\n" +
        "catch e: NetworkError { print(e.type) }\n" +
        "try { accept(listener, 10) }\n" +
        "catch e: NetworkError { print(e.message) }\n" +
        "client = connect(\"127.0.0.1\", local_port(listener), 1000)\n" +
        "server = accept(listener, 1000)\n" +
        "try { receive(server, 1, 0) }\n" +
        "catch e: NetworkError { print(e.message) }\n" +
        "try { receive(server, 0, 1000) }\n" +
        "catch e: NetworkError { print(e.type) }\n" +
        "try { connect(\"localhost\", 80, 0) }\n" +
        "catch e: NetworkError { print(e.type) }\n" +
        "try { listen(\"127.0.0.1\", 65536, 4) }\n" +
        "catch e: NetworkError { print(e.type) }\n" +
        "try { send(listener, bytes(\"x\"), 0) }\n" +
        "catch e: NetworkError { print(e.type) }\n" +
        "print(send(client, bytes([]), 0))\n" +
        "close(client)\n" +
        "close(server)\n" +
        "close(listener)\n", "NetworkError\n" +
        "accept timed out\n" +
        "receive timed out\n" +
        "NetworkError\n" +
        "NetworkError\n" +
        "NetworkError\n" +
        "NetworkError\n" +
        "0\n")

fn failed_connect_and_bind_cleanup(fixture)
    root = temp_path(fixture)
    install_port_helper(root)
    code = "from port_helper import load_port\n" + imports + "port = load_port()\nn = 0\nfor i in 0..64\n" +
        "    try { connect(\"127.0.0.1\", port, 1000) }\n" +
        "    catch e: NetworkError { if find(e.message, \"cannot connect: \") == 0 { n = n + 1 } }\n" +
        "    try { listen(\"127.0.0.1\", port, 4) }\n" +
        "    catch e: NetworkError { if find(e.message, \"cannot bind or listen: \") == 0 { n = n + 1 } }\n" +
        "listener = listen(\"127.0.0.1\", 0, 4)\n" +
        "print(n, local_port(listener) > 0)\nclose(listener)\n"
    write_text(root + "/main.bb", code)
    native_command(repo, root, "bluebird", ["build", "main.bb", "--release", "--strip"], "", "", "")
    cmd = repo + "/build/bluebird"
    for args in [[cmd, "main.bb"], [cmd, "--module-root", root, "main.bbc"],
        [repo + "/build/bbvm", "--module-root", root, "main.bbc"]]
        limited = ["sh", "-c", "ulimit -n 32; exec \"$@\"", "descriptor-limit"]
        for arg in args { append(limited, arg) }
        result = run_client(root, repo + "/build/loopback-test-peer", "reserve", limited)
        assert_true(not result["timed_out"], "low-descriptor test timed out")
        assert_equal(result["exit_code"], 0, string(result["stderr"]) + read_text(root + "/peer.stderr"))
        assert_equal(len(result["stderr"]), 0, string(result["stderr"]))
        assert_equal(string(result["stdout"]), "128 true\n", string(args))

run_fixtures_or_fail([test_case("udp datagrams", udp_datagrams),
    test_case("round trip", round_trip),
    test_case("resolve", resolve),
    test_case("tcp helpers", tcp_helpers),
    test_case("partial receive",partial_receive),
    test_case("exact receive timeout progress", exact_receive_timeout_progress),
    test_case("ipv6", ipv6),
    test_case("scoped address round trip", scoped_address_round_trip),
    test_case("timeouts and invalid inputs", timeouts_and_invalid_inputs),
    test_case("failed connect and bind release descriptors", failed_connect_and_bind_cleanup)], "", setup, teardown)
