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
imports = "from box import create\nfrom box import read_box\nfrom box import close_box\n" +
          "from box import visit\nfrom box import keep\n"

fn setup(name)
    fixture = temp_dir()
    root = temp_path(fixture)
    copy_extension(repo, root, "box")
    invoke(["mkdir", "-p", root + "/sample/lib"], 0)
    invoke(["cp", "--", "build/sample.so", root + "/sample/lib/sample.so"], 0)
    write_text(root + "/sample/sample.bbi", "pub fn twice(x: int32) -> int32\n")
    write_text(root + "/sample/bluebird.toml", "format = 1\n[module]\nname = \"sample\"\nversion = \"1.0.0\"\n" +
               "interface = \"sample.bbi\"\n[native]\nabi = \"0.1\"\nfunctions = [\"twice\"]\n[native.targets]\n" +
               "linux-x86_64 = \"lib/sample.so\"\nlinux-arm64 = \"lib/sample.so\"\n")
    return fixture

fn teardown(fixture) { close_temp(fixture) }

fn run_all(fixture, code, expected, events)
    root = temp_path(fixture)
    write_text(root + "/main.bb", imports + code)
    native_command(repo, root, "bluebird", ["check", "main.bb"], "", "", "")
    assert_equal(native_command(repo, root, "bluebird", ["main.bb"], "", "", events), expected, "resource source output")
    for flags in [[], ["--strip", "--release"]]
        args = ["build", "main.bb", "-o", "main.bbc"]
        for flag in flags { append(args, flag) }
        native_command(repo, root, "bluebird", args, "", "", "")
        native_command(repo, root, "bluebird", ["verify", "main.bbc"], "", "", "")
        listing = native_command(repo, root, "bluebird", ["disasm", "main.bbc"], "", "", "")
        assert_true(find(listing, "resource") >= 0 and find(listing, "abi 0.2") >= 0, "resource image metadata")
        for exe in ["bluebird", "bbvm"]
            actual = native_command(repo, root, exe, ["--module-root", root, "main.bbc"], "", "", events)
            assert_equal(actual, expected, "resource image output")
            native_command(repo, root, exe, ["--no-native", "--module-root", root, "main.bbc"], "", "disabled", "")

fn bytes_during_reentrant_close(fixture)
    run_all(fixture, "fn shutdown(item: resource)\n    data: bytes = bytes([0, read_box(" +
        "item), 255])\n    f = open(\"data\", \"w+b\")\n    f.write(data)\n    cl" +
        "ose_box(item)\n    f.seek(0)\n    print(data == f.read_bytes())\n   " +
        " f.close()\nr: resource = create(42)\nitems = [r, bytes([255, 0])]\n" +
        "print(visit(items[0], shutdown))\nprint(list(items[1]))\n", "true\n42\n[255, 0]\n", "IDSU")

fn bytes_and_resource_references(fixture)
    run_all(fixture, "fn swap(x: ref bytes, r: ref resource)\n    @x = bytes([read_box(r" +
        ")])\n    @r = create(99)\nr: resource = create(41)\nb: bytes = bytes" +
        "([])\nalias_b = ref b\nalias_r = ref r\nswap(alias_b, alias_r)\nprint" +
        "(list(b), read_box(r))\n", "[41] 99\n", "IDDSU")

fn alias_and_reentrant_close(fixture)
    run_all(fixture, "fn shutdown(item: resource) { close_box(item) }\nfn identity(x: re" +
        "source) -> resource { return x }\nmaker = create\nr: resource = ide" +
        "ntity(maker(42))\ncopies = [r]\nprint(read_box(copies[0]))\nprint(vi" +
        "sit(r, shutdown))\nclose_box(copies[0])\ntry { read_box(r) }\ncatch " +
        "e: ClosedError { print(e.message) }\n", "42\n42\nclosed\n", "IDSU")

fn resource_reference(fixture)
    run_all(fixture, "fn replace(item: ref resource)\n    @item = create(99)\nr: resource" +
        " = create(7)\nold = r\nalias = ref r\nreplace(alias)\nprint(read_box(" +
        "old), read_box(r))\nclose_box(old)\nclose_box(r)\n", "7 99\n", "IDDSU")

fn callback_throw(fixture)
    run_all(fixture, "fn stop(item: resource)\n    close_box(item)\n    throw ClosedError" +
        "(\"stopped\")\ntry { visit(create(1), stop) }\ncatch e: ClosedError {" +
        " print(e.message) }\n", "stopped\n", "IDSU")

fn retained_at_shutdown(fixture)
    run_all(fixture, "keep(create(7))", "", "IDSU")

fn legacy_and_new_provider(fixture)
    run_all(fixture, "from sample import twice\nr = create(twice(21))\nprint(read_box(r))" +
        "\nclose_box(r)\n", "42\n", "ILIDSSUU")

fn wrong_value(fixture)
    root = temp_path(fixture)
    write_text(root + "/main.bb", imports + "read_box(123)")
    native_command(repo, root, "bluebird", ["main.bb"], "", "type", "ISU")

fn wrong_abi(fixture)
    root = temp_path(fixture)
    write_text(root + "/main.bb", imports + "keep(create(1))")
    native_command(repo, root, "bluebird", ["build", "main.bb"], "", "", "")
    config = root + "/box/bluebird.toml"
    write_text(config, join(split(read_text(config), "0.2"), "0.1"))
    native_command(repo, root, "bbvm", ["--module-root", root, "main.bbc"], "", "ABI", "")
    native_command(repo, root, "bluebird", ["check", "main.bb"], "", "ABI", "")
    native_command(repo, root, "bluebird", ["sdk", "generate", "box"], "", "ABI", "")

fn mixed_interface(fixture)
    root = temp_path(fixture)
    config = root + "/box/bluebird.toml"
    write_text(config, join(split(read_text(config), "[native]"), "source = \"box.bb\"\n[native]"))
    body = "pub fn pass_box(item: resource) -> resource"
    interface = root + "/box/box.bbi"
    write_text(interface, read_text(interface) + body + "\n")
    write_text(root + "/box/box.bb", body + " { return item }\n")
    run_all(fixture, "from box import pass_box\nr = pass_box(create(12))\nprint(r, read_box(r))\nclose_box(r)\n",
            "<resource> 12\n", "IDSU")

fn wrong_entry_point(fixture)
    root = temp_path(fixture)
    invoke(["cp", "--", "build/sample.so", root + "/box/box.so"], 0)
    write_text(root + "/main.bb", imports + "keep(create(1))")
    native_command(repo, root, "bluebird", ["main.bb"], "", "bb_module_init_v2", "LU")

fn wire(fixture)
    root = temp_path(fixture)
    image = root + "/main.bbc"
    good = [1, 0, 25, 0]
    v2 = [1, 1, 2, 131072]
    write_binary_fixture(image, external_vector(good, v2, bytes([1, 0])))
    native_command(repo, root, "bluebird", ["verify", image], "", "", "")
    for item in [[good, [1, 1, 2, 65536]], [[1, 1, 3, 25, 0, 5, 0], [1, 1, 2, 65536]],
                 [[1, 0, 24, 0], v2], [good, [1, 1, 2, 262144]]]
        write_binary_fixture(image, external_vector(item[0], item[1], bytes([1, 0])))
        native_command(repo, root, "bluebird", ["verify", image], "", "BBVM:", "")

run_fixtures_or_fail([test_case("packed bytes during reentrant close", bytes_during_reentrant_close),
    test_case("bytes and resource references", bytes_and_resource_references),
    test_case("alias and reentrant close", alias_and_reentrant_close), test_case("resource reference", resource_reference),
    test_case("callback throw", callback_throw), test_case("wrong resource value", wrong_value),
    test_case("retained at shutdown", retained_at_shutdown), test_case("legacy and new provider", legacy_and_new_provider),
    test_case("wrong resource ABI", wrong_abi), test_case("mixed native interface", mixed_interface),
    test_case("wrong entry point", wrong_entry_point), test_case("resource wire linkage", wire)], "", setup, teardown)
