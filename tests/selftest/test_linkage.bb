from bbvm_vectors import linkage_vectors
from harness import invoke
from native_harness import native_command
from testenv import temp_dir
from testenv import temp_path
from testenv import close_temp
from testlib import assert_equal
from testlib import assert_true
from testlib import read_binary_fixture
from testlib import write_binary_fixture
from testlib import run_fixtures_or_fail
from testlib import test_case
from std.string import trim
from std.string import find
from std.string import join
from std.string import split

repo = trim(string(invoke(["pwd"], 0)["stdout"]))
manifest = "format = 1\n[module]\nname = \"sample\"\nversion = \"1.0.0\"\n" +
    "interface = \"sample.bbi\"\n[native]\nabi = \"0.1\"\nfunctions = [\"twice\"]\n" +
    "[native.targets]\nlinux-arm64 = \"lib/sample.so\"\n"
declaration = "pub fn twice(x: int32) -> int32\n"

fn replace(text, old, replacement) { return join(split(text, old), replacement) }

fn setup(name)
    fixture = temp_dir()
    root = temp_path(fixture)
    invoke(["mkdir", root + "/sample"], 0)
    write_text(root + "/sample/bluebird.toml", manifest)
    write_text(root + "/sample/sample.bbi", declaration)
    write_text(root + "/app.bb", "from sample import twice\nprint(0)\nprint(twice(21))\nf = twice\nprint(f(4))\n")
    return fixture

fn teardown(fixture) { close_temp(fixture) }

fn command(root, args, error)
    return native_command(repo, root, "bluebird", args, "", error, "")
fn build(root, error) { command(root, ["build", "app.bb", "-o", "app.bbc"], error) }

fn host(root, output)
    args = [repo + "/build/linkage-test", root + "/app.bbc"]
    assert_equal(string(invoke(args, 0)["stdout"]), output, "hosted native output")
    append(args, "mismatch")
    assert_equal(len(invoke(args, 1)["stdout"]), 0, "mismatched provider")

fn wire(fixture)
    root = temp_path(fixture)
    vectors = linkage_vectors()
    assert_equal(len(vectors), 14, "linkage vector count")
    for item in vectors
        write_binary_fixture(root + "/app.bbc", item[1])
        error = "*"
        if item[0] { error = "" }
        command(root, ["verify", "app.bbc"], error)

fn native(fixture)
    root = temp_path(fixture)
    build(root, "")
    command(root, ["verify", "app.bbc"], "")
    assert_true(find(command(root, ["disasm", "app.bbc"], ""), "CALL_EXTERNAL") >= 0, "external opcode")
    assert_true(find(command(root, ["inspect", "app.bbc"], ""), "sample") >= 0, "module record")
    blob = read_binary_fixture(root + "/app.bbc", 1048576)
    needle = bytes("sample.so")
    for i in 0..(len(blob) - len(needle) + 1)
        match = true
        for j in 0..len(needle)
            if blob[i + j] != needle[j] { match = false }
        assert_true(not match, "provider path leaked into image")
    command(root, ["app.bb"], "sample")
    for exe in ["bluebird", "bbvm"]
        native_command(repo, root, exe, ["--module-root", root, "app.bbc"], "", "sample", "")
    host(root, "0\n42\n8\n")

fn source_manifest(root)
    write_text(root + "/sample/bluebird.toml", replace(manifest, "[native]", "source = \"sample.bb\"\n[native]"))

fn mixed(fixture)
    root = temp_path(fixture)
    source_manifest(root)
    report = "pub fn report(x: int32) -> int32\n"
    write_text(root + "/sample/sample.bbi", report + declaration)
    write_text(root + "/app.bb", "from sample import report\nprint(report(20))\n")
    path = root + "/sample/sample.bb"
    write_text(path, report + "    return twice(x)\n")
    build(root, "")
    host(root, "40\n")
    for bad in [declaration, replace(report, "x:", "y:"), replace(report, "int32", "int64")]
        write_text(path, bad + "    return 1\n")
        build(root, "*")

fn native_reference(fixture)
    root = temp_path(fixture)
    write_text(root + "/sample/sample.bbi", replace(declaration, "x: int32", "x: ref int32"))
    write_text(root + "/app.bb", "from sample import twice\nx: int32 = 5\nr = ref x\n" +
        "fn forward(a: ref int32) -> int32 { return twice(a) }\nprint(forward(r))\n" +
        "f = twice\nprint(f(r))\nprint(x)\nx = -1\ntry { twice(r) }\n" +
        "catch err: Error { print(err.message) }\n")
    build(root, "")
    result = invoke([repo + "/build/linkage-test", root + "/app.bbc", "ref"], 0)
    assert_equal(string(result["stdout"]), "10\n20\n20\nnegative\n", "hosted reference and throw")

fn source_reference(fixture)
    root = temp_path(fixture)
    source_manifest(root)
    fn_decl = "pub fn increment(x: ref int32) -> none\n"
    write_text(root + "/sample/sample.bbi", declaration + fn_decl)
    write_text(root + "/sample/sample.bb", fn_decl + "    @x = x + 1\n")
    prefix = "from sample import increment\nx: int32 = 10\nr = ref x\n"
    write_text(root + "/app.bb", prefix + "increment(r)\nf = increment\nf(r)\nprint(x)\n")
    build(root, "")
    host(root, "12\n")
    for arg in ["x", "1"]
        write_text(root + "/app.bb", prefix + "increment(" + arg + ")\n")
        build(root, "")
        result = invoke([repo + "/build/linkage-test", root + "/app.bbc"], 1)
        assert_true(find(string(result["stderr"]), "reference") >= 0, "reference diagnostic")

fn portable(fixture)
    root = temp_path(fixture)
    build(root, "")
    command(root, ["check","--deployment","app.bb"], "missing or incompatible library")
    command(root, ["check","--deployment","--module-root",root,"app.bbc"], "missing or incompatible library")
    original = read_binary_fixture(root + "/app.bbc", 1048576)
    write_text(root + "/sample/bluebird.toml", replace(manifest, "linux-arm64", "linux-x86_64"))
    build(root, "")
    assert_equal(read_binary_fixture(root + "/app.bbc", 1048576), original, "target-independent bytecode")
    write_text(root + "/sample/bluebird.toml", split(manifest, "[native]")[0] + "source = \"sample.bb\"\n")
    write_text(root + "/sample/sample.bb", declaration + "    return x * 2\n")
    assert_equal(command(root, ["app.bb"], ""), "0\n42\n8\n", "pure source provider")
    write_text(root + "/sample.bb", "")
    command(root, ["app.bb"], "ambiguous")

fn invalid(fixture)
    root = temp_path(fixture)
    interface = root + "/sample/sample.bbi"
    for decl in [declaration + declaration, declaration + "    return x\n", "fn twice(x: int32) -> int32\n",
        split(declaration, " ->")[0], replace(declaration, ": int32", ""),
        replace(declaration, "x:", "x: int32, x:"), replace(declaration, ": int32", ": none"),
        declaration + "print(1)\n"]
        write_text(interface, decl)
        build(root, "*")
    write_text(interface, declaration)
    path = root + "/sample/bluebird.toml"
    for bad in [manifest + "a = \"b\"\n", replace(manifest, "1.0.0", "01.0.0"),
        replace(manifest, "sample.bbi", "../sample.bbi"), manifest + manifest]
        write_text(path, bad)
        build(root, "*")
    write_binary_fixture(path, bytes(manifest) + bytes([35, 255]))
    build(root, "*")
    write_text(path, manifest)
    outside = root + "/outside.bbi"
    invoke(["mv", interface, outside], 0)
    invoke(["ln", "-s", outside, interface], 0)
    build(root, "*")

fn uncaught(fixture)
    root = temp_path(fixture)
    write_text(root + "/app.bb", "from sample import twice\ntwice(-1)\n")
    build(root, "")
    stderr = string(invoke([repo + "/build/linkage-test", root + "/app.bbc"], 1)["stderr"])
    assert_true(find(stderr, "sample.twice (native)") >= 0, stderr)
    assert_true(find(stderr, "app.bb:2") >= 0, stderr)

fn shared_signature(fixture)
    root = temp_path(fixture)
    write_text(root + "/sample/sample.bbi", declaration + replace(declaration, "twice", "again"))
    write_text(root + "/sample/bluebird.toml", replace(manifest, "[\"twice\"]", "[\"twice\", \"again\"]"))
    build(root, "")
    command(root, ["verify", "app.bbc"], "")
    data = read_binary_fixture(root + "/app.bbc", 1048576)
    pos = 0
    for i in 0..8 { pos = pos * 256 + data[239 - i] }
    count = 0
    for i in 0..4 { count = count * 256 + data[pos + 3 - i] }
    assert_equal(count, 1, "shared signature is serialized once")

fn vector_example(fixture)
    root = temp_path(fixture)
    config = replace(replace(manifest, "twice", "dot_product"), "[native]", "source = \"sample.bb\"\n[native]")
    write_text(root + "/sample/bluebird.toml", config)
    args = "(x1: float64, y1: float64, x2: float64, y2: float64)"
    report = "pub fn dot_report" + args + " -> string\n"
    write_text(root + "/sample/sample.bbi", "pub fn dot_product" + args + " -> float64\n" + report)
    write_text(root + "/sample/sample.bb", report + "    return f\"dot = {dot_product(x1, y1, x2, y2)}\"\n")
    write_text(root + "/app.bb", "from sample import dot_report\nprint(dot_report(2.0, 3.0, 4.0, 5.0))\n")
    build(root, "")
    assert_true(find(command(root, ["disasm", "app.bbc"], ""), "dot_product") >= 0, "missing C export")

run_fixtures_or_fail([test_case("independent linkage wire vectors", wire),
    test_case("in-process native registration", native), test_case("mixed providers", mixed),
    test_case("hosted native reference and throw", native_reference),
    test_case("source reference contracts", source_reference), test_case("portable metadata", portable),
    test_case("invalid declarations and paths", invalid), test_case("uncaught native throw", uncaught),
    test_case("shared native signature", shared_signature), test_case("mixed vector example", vector_example)],
    "", setup, teardown)
