from harness import invoke
from native_harness import native_command
from testenv import temp_dir
from testenv import temp_path
from testenv import close_temp
from testlib import assert_equal
from testlib import read_binary_fixture
from testlib import write_binary_fixture
from testlib import run_fixtures_or_fail
from testlib import test_case
from std.string import trim
from std.string import split
from std.string import join

repo = trim(string(invoke(["pwd"], 0)["stdout"]))
machine = trim(string(invoke(["uname", "-m"], 0)["stdout"]))
target = "linux-x86_64"
other_target = "linux-arm64"
if machine == "aarch64"
    target = "linux-arm64"
    other_target = "linux-x86_64"

manifest = "format = 1\n[module]\nname = \"sample\"\nversion = \"1.0.0\"\n" +
    "interface = \"sample.bbi\"\n[native]\nabi = \"0.1\"\nfunctions = [\"twice\"]\n" +
    "[native.targets]\n" + target + " = \"lib/sample.so\"\n"
interface = "pub fn twice(x: int32) -> int32\n"
source = "from sample import twice\nprint(0)\nprint(twice(21))\nf = twice\nprint(f(4))\n"

fn replace(value, old, replacement) { return join(split(value, old), replacement) }

fn command(root, exe, args, error, events)
    return native_command(repo, root, exe, args, "", error, events)

fn launch_image(root, exe, error, events)
    return command(root, exe, ["--module-root", root, "main.bbc"], error, events)

fn setup(name)
    fixture = temp_dir()
    root = temp_path(fixture)
    invoke(["mkdir", "-p", root + "/sample/lib"], 0)
    invoke(["cp", repo + "/build/sample.so", root + "/sample/lib/sample.so"], 0)
    write_text(root + "/sample/bluebird.toml", manifest)
    write_text(root + "/sample/sample.bbi", interface)
    write_text(root + "/main.bb", source)
    command(root, "bluebird", ["build", "main.bb", "-o", "main.bbc"], "", "")
    return fixture

fn teardown(fixture) { close_temp(fixture) }

fn launch(fixture)
    root = temp_path(fixture)
    assert_equal(command(root, "bluebird", ["main.bb"], "", "LISU"), "0\n42\n8\n", "direct launch")
    for exe in ["bluebird", "bbvm"]
        assert_equal(launch_image(root, exe, "", "LISU"), "0\n42\n8\n", exe)

fn metadata_only(fixture)
    root = temp_path(fixture)
    command(root, "bluebird", ["check", "main.bb"], "", "")
    for action in ["verify", "inspect", "disasm"]
        command(root, "bluebird", [action, "main.bbc"], "", "")
    path = root + "/main.bbc"
    data = read_binary_fixture(path, 1048576)
    octets = []
    for i in 0..(len(data) - 1) { append(octets, data[i]) }
    write_binary_fixture(path, bytes(octets))
    launch_image(root, "bbvm", "BBVM", "")

fn disabled(fixture)
    root = temp_path(fixture)
    invoke([repo + "/build/linkage-test", root + "/main.bbc", "disabled"], 0)
    command(root, "bluebird", ["--no-native", "main.bb"], "disabled", "")
    for exe in ["bluebird", "bbvm"]
        command(root, exe, ["--no-native", "--module-root", root, "main.bbc"], "disabled", "")
        command(root, exe, ["main.bbc"], "--module-root", "")
    write_text(root + "/main.bb", "print(7)\n")
    command(root, "bluebird", ["build", "main.bb", "-o", "main.bbc"], "", "")
    assert_equal(command(root, "bluebird", ["--no-native", "main.bb"], "", ""), "7\n", "pure source")
    assert_equal(command(root, "bbvm", ["--no-native", "main.bbc"], "", ""), "7\n", "pure image")

fn metadata_mismatch(fixture)
    root = temp_path(fixture)
    path = root + "/sample/bluebird.toml"
    for changed in [replace(manifest, "1.0.0", "2.0.0"), replace(manifest, "0.1", "0.2"),
        replace(manifest, "twice", "different"), manifest + "extra = 1\n",
        replace(manifest, target, other_target)]
        write_text(path, changed)
        launch_image(root, "bbvm", "*", "")
    write_text(path, replace(manifest, "1.0.0", "1.2.3"))
    launch_image(root, "bluebird", "expected 1.0.0, found 1.2.3", "")
    write_text(path, manifest)
    write_text(root + "/sample/sample.bbi", replace(interface, "int32", "int64"))
    launch_image(root, "bluebird", "twice", "")

fn outside_root(fixture)
    root = temp_path(fixture)
    lib = root + "/sample/lib/sample.so"
    outside = root + "/outside.so"
    invoke(["mv", lib, outside], 0)
    invoke(["ln", "-s", outside, lib], 0)
    launch_image(root, "bluebird", "sample", "")
    command(root, "bluebird", ["main.bb"], "sample", "")
    invoke(["rm", lib], 0)
    launch_image(root, "bbvm", "sample", "")
    write_text(lib, "not an ELF")
    launch_image(root, "bluebird", target, "")

fn source_error_cleanup(fixture)
    root = temp_path(fixture)
    write_text(root + "/main.bb", "from sample import twice\nprint(twice(-1))\n")
    command(root, "bluebird", ["main.bb"], "negative", "LISU")

fn registration(fixture)
    root = temp_path(fixture)
    for mode in ["mismatch", "fail"]
        native_command(repo, root, "bluebird", ["--module-root", root, "main.bbc"], mode, "sample", "LISU")
    invoke(["cp", repo + "/build/missing.so", root + "/sample/lib/sample.so"], 0)
    launch_image(root, "bbvm", "bb_module_init_v1", "LU")

fn nested_project(fixture)
    root = temp_path(fixture)
    invoke(["mkdir", root + "/nested", root + "/trusted"], 0)
    invoke(["mv", root + "/sample", root + "/nested/sample"], 0)
    invoke(["mv", root + "/main.bb", root + "/nested/other.bb"], 0)
    assert_equal(command(root, "bluebird", ["nested/other.bb"], "", "LISU"), "0\n42\n8\n", "nested source")
    invoke(["ln", "-s", root + "/nested/sample", root + "/trusted/sample"], 0)
    command(root, "bbvm", ["--module-root", root + "/trusted", "main.bbc"], "sample", "")

fn mixed_provider(fixture)
    root = temp_path(fixture)
    write_text(root + "/sample/bluebird.toml", replace(manifest, "[native]", "source = \"sample.bb\"\n[native]"))
    report = "pub fn report(x: int32) -> int32\n"
    write_text(root + "/sample/sample.bbi", interface + report)
    write_text(root + "/sample/sample.bb", report + "    return twice(x)\n")
    write_text(root + "/main.bb", "from sample import report\nprint(report(9))\n" +
        "try { report(-1) }\ncatch e: Error { print(e.message) }\n")
    command(root, "bluebird", ["build", "main.bb", "--strip", "-o", "main.bbc"], "", "")
    assert_equal(command(root, "bluebird", ["main.bb"], "", "LISU"), "18\nnegative\n", "mixed source")
    assert_equal(launch_image(root, "bbvm", "", "LISU"), "18\nnegative\n", "mixed image")

fn metadata_preflight(fixture)
    root = temp_path(fixture)
    invoke(["mkdir", root + "/zeta"], 0)
    write_text(root + "/zeta/bluebird.toml", replace(replace(manifest, "sample", "zeta"), "twice", "other"))
    write_text(root + "/zeta/zeta.bbi", replace(interface, "twice", "other"))
    write_text(root + "/main.bb", "from zeta import other\n" + source)
    command(root, "bluebird", ["build", "main.bb", "-o", "main.bbc"], "", "")
    launch_image(root, "bluebird", "zeta", "")

run_fixtures_or_fail([test_case("source and image launch", launch),
    test_case("metadata commands do not load providers", metadata_only),
    test_case("native code disabled", disabled),
    test_case("metadata mismatch", metadata_mismatch),
    test_case("provider outside root or unreadable", outside_root),
    test_case("source error cleanup", source_error_cleanup),
    test_case("native registration failures", registration),
    test_case("nested project resolution", nested_project),
    test_case("mixed source and native provider", mixed_provider),
    test_case("validate all metadata before loading", metadata_preflight)], "", setup, teardown)
