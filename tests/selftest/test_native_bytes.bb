from harness import invoke
from native_harness import copy_extension
from native_harness import native_command
from bbvm_vectors import external_vector
from testenv import temp_dir
from testenv import temp_path
from testenv import close_temp
from testlib import assert_equal
from testlib import assert_true
from testlib import write_binary_fixture
from testlib import test_case
from testlib import run_fixtures_or_fail
from std.string import trim
from std.string import split
from std.string import find

repo = trim(string(invoke(["pwd"], 0)["stdout"]))

fn setup(name)
    fixture = temp_dir()
    root = temp_path(fixture)
    copy_extension(repo, root, "packet")
    program = "from packet import make_packet\nfrom packet import inspect_packet\nfrom packet import empty_packet\n"
    program = program + "fn churn()\n    data = bytes([1, 2, 3])\n    print(len(data))\n"
    program = program + "packet: bytes = make_packet()\nprint(list(packet), len(empty_packet()))\nprint(inspect_packet(packet, churn))\n"
    write_text(root + "/main.bb", program)
    return fixture

fn teardown(fixture) { close_temp(fixture) }

fn round_trip(fixture)
    root = temp_path(fixture)
    expected = "[0, 255, 128, 65] 0\n3\n255\n"
    assert_equal(native_command(repo, root, "bluebird", ["main.bb"], "", "", ""), expected, "packed byte source")
    for flags in [[], ["--release", "--strip"]]
        args = ["build", "main.bb", "-o", "main.bbc"]
        for flag in flags { append(args, flag) }
        native_command(repo, root, "bluebird", args, "", "", "")
        native_command(repo, root, "bluebird", ["verify", "main.bbc"], "", "", "")
        disasm = native_command(repo, root, "bluebird", ["disasm", "main.bbc"], "", "", "")
        assert_true(find(disasm, "abi 0.3") >= 0, "missing ABI in disassembly")
        for exe in ["bluebird", "bbvm"]
            actual = native_command(repo, root, exe, ["--module-root", root, "main.bbc"], "", "", "")
            assert_equal(actual, expected, "packed byte image")

fn buffers(fixture)
    root = temp_path(fixture)
    write_text(root + "/main.bb", "from packet import make_packet\nmake_packet()\n")
    for item in [["null-input", "missing packed bytes"], ["oversize", "object too large"], ["wrong-view", "type mismatch"]]
        native_command(repo, root, "bluebird", ["main.bb"], item[0], item[1], "")

fn wire(fixture)
    root = temp_path(fixture)
    for minor in [1, 2, 3]
        for signature in [[1, 0, 26, 0], [1, 1, 3, 26, 0, 5, 0]]
            data = external_vector(signature, [1, 1, 2, minor * 65536], bytes([1, 0]))
            write_binary_fixture(root + "/main.bbc", data)
            error = ""
            if minor != 3 { error = "requires ABI 0.3" }
            native_command(repo, root, "bluebird", ["verify", "main.bbc"], "", error, "")

fn older_abi(fixture)
    root = temp_path(fixture)
    path = root + "/packet/bluebird.toml"
    manifest = read_text(path)
    for minor in [1, 2]
        write_text(path, join(split(manifest, "0.3"), "0." + string(minor)))
        native_command(repo, root, "bluebird", ["check", "main.bb"], "", "requires ABI 0.3", "")

run_fixtures_or_fail([test_case("packed bytes round trip", round_trip),
    test_case("invalid native buffers", buffers), test_case("packed bytes linkage", wire),
    test_case("older ABI rejects packed bytes", older_abi)], "", setup, teardown)
