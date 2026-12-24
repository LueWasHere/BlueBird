from harness import invoke
from testenv import run_process
from testenv import temp_dir
from testenv import temp_path
from testenv import close_temp
from testlib import assert_equal
from testlib import assert_true
from testlib import run_fixtures_or_fail
from testlib import test_case
from std.string import find
from std.string import split
from std.string import trim

fn stage_sdk()
    fixture = temp_dir()
    root = temp_path(fixture)
    invoke(["env", "-u", "MAKEFLAGS", "-u", "MFLAGS", "make", "-s", "install-sdk",
            "PREFIX=/opt/bluebird", "DESTDIR=" + root + "/stage"], 0)
    invoke(["mv", "--", root + "/stage/opt/bluebird", root + "/relocated sdk"], 0)
    return fixture

installed = stage_sdk()
prefix = temp_path(installed) + "/relocated sdk"
bb = prefix + "/bin/bluebird"
vm = prefix + "/bin/bbvm"
example = prefix + "/share/bluebird/examples/vector"

fn setup(name) { return temp_dir() }
fn teardown(fixture) { close_temp(fixture) }

fn run_sdk(root, args, reject)
    cmd = ["env", "-u", "BLUEBIRD_STDLIB", "-u", "CPATH", "-u", "C_INCLUDE_PATH",
           "-u", "CPLUS_INCLUDE_PATH", "-u", "MAKEFLAGS", "-u", "MFLAGS", "BBVM_GC_STRESS=1"]
    for token in args { append(cmd, token) }
    result = run_process(cmd, root, 30000, 1048576)
    error = string(result["stderr"])
    assert_true(not result["timed_out"], "relocated SDK command timed out: " + string(args))
    assert_true(find(error, "Sanitizer") < 0 and find(error, "runtime error:") < 0, error)
    if reject
        assert_true(result["exit_code"] > 0, "expected SDK command to fail")
        return error
    assert_equal(result["exit_code"], 0, error)
    return string(result["stdout"])

fn sdk(root, option)
    return trim(run_sdk(root, [bb, "sdk", option], false))

fn replace(text, old, replacement)
    return join(split(text, old), replacement)

fn copy_example(root)
    run_sdk(root, ["cp", "-R", "--", example + "/.", root], false)

fn layout(fixture)
    root = temp_path(fixture)
    arch = trim(run_sdk(root, ["uname", "-m"], false))
    assert_true(arch == "x86_64" or arch == "aarch64", "unexpected SDK target architecture")
    target = "linux-x86_64"
    if arch == "aarch64" { target = "linux-arm64" }
    assert_equal(sdk(root, "--target"), target, "SDK target")
    assert_equal(sdk(root, "--abi"), "0.3", "SDK ABI")
    assert_equal(sdk(root, "--include-dir"), prefix + "/include", "relocated headers")
    for file in ["include/bluebird.h", "include/bluebird_abi.h", "share/bluebird/LICENSE",
                 "share/bluebird/docs/sdk.md", "share/bluebird/std/math.bb"]
        run_sdk(root, ["test", "-f", prefix + "/" + file], false)
    write_text(root + "/app.bb", "print(gcd(84, 30))\n")
    assert_equal(run_sdk(root, [bb, "app.bb"], false), "6\n", "relocated stdlib")

fn abi_guard(fixture)
    root = temp_path(fixture)
    write_text(root + "/probe.c", "#include <bluebird_abi.h>\n")
    run_sdk(root, ["cc", "-std=c17", "-pedantic-errors", "-I", sdk(root, "--include-dir"),
                   "-fsyntax-only", "probe.c"], false)
    run_sdk(root, ["cp", "-R", "--", prefix + "/include", "broken"], false)
    path = root + "/broken/bluebird.h"
    write_text(path, replace(read_text(path), "abi_major, abi_minor", "abi_minor, abi_major"))
    run_sdk(root, ["cc", "-std=c17", "-Ibroken", "-fsyntax-only", "probe.c"], true)

fn generation(fixture)
    root = temp_path(fixture)
    copy_example(root)
    generated = trim(run_sdk(root, [bb, "sdk", "generate", "vector"], false))
    assert_equal(generated, trim(run_sdk(root, [bb, "sdk", "generate", root + "/vector"], false)),
                 "relative and absolute provider generation")
    assert_true(find(generated, "bb_impl_dot_product") >= 0, "missing native export")
    assert_true(find(generated, "bb_impl_dot_report") < 0 and find(generated, root) < 0,
                "generated header leaked source information")
    interface = root + "/vector/vector.bbi"
    original = read_text(interface)
    for invalid in [original + original, replace(original, "dot_product", "missing"), replace(original, "dot_report", "missing")]
        write_text(interface, invalid)
        run_sdk(root, [bb, "sdk", "generate", "vector"], true)
    write_text(interface, original)
    manifest = root + "/vector/bluebird.toml"
    write_text(manifest, replace(read_text(manifest), "name = \"vector\"", "name = \"bad-name\""))
    run_sdk(root, [bb, "sdk", "generate", "vector"], true)

fn zero_arity(fixture)
    root = temp_path(fixture)
    copy_example(root)
    pkg = root + "/vector/"
    manifest = pkg + "bluebird.toml"
    write_text(manifest, replace(replace(read_text(manifest), "source = \"vector.bb\"", ""),
                                "[\"dot_product\"]", "[\"zero\", \"answer\"]"))
    write_text(pkg + "vector.bbi", "pub fn zero() -> int32\npub fn answer() -> int32\n")
    generated = run_sdk(root, [bb, "sdk", "generate", "vector"], false)
    assert_true(find(generated, "bb_impl_zero") >= 0 and find(generated, "bb_impl_answer") >= 0, "missing exports")
    provider = "#include \"exports.h\"\nstatic const BBApi *api;\n"
    for item in [["zero", "0"], ["answer", "42"]]
        provider = provider + "static BBStatus bb_impl_" + item[0] + "(BBContext *c) {\n    BBHandle h;\n"
        provider = provider + "    if (api->integer(c, " + item[1] + ", &h)) return BB_PANIC;\n    return api->result(c,h);\n}\n"
    provider = provider + "BBStatus bb_module_init_v1(const BBApi *a, BBModule *m) {\n"
    provider = provider + "    api = a;\n    return bb_register_exports(a,m,NULL,NULL);\n}\n"
    write_text(pkg + "provider.c", provider)
    run_sdk(root, ["make", "-s", "BLUEBIRD=" + bb], false)
    write_text(root + "/main.bb", "from vector import answer\nfrom vector import zero\nprint(answer() + zero())\n")
    assert_equal(run_sdk(root, [bb, "main.bb"], false), "42\n", "zero-arity result")

fn consumer(fixture)
    root = temp_path(fixture)
    copy_example(root)
    run_sdk(root, ["make", "-s", "BLUEBIRD=" + bb], false)
    run_sdk(root, [bb, "build", "main.bb", "-o", "main.bbc"], false)
    for args in [[bb, "main.bb"], [bb, "--module-root", ".", "main.bbc"], [vm, "--module-root", ".", "main.bbc"]]
        assert_equal(run_sdk(root, args, false), "dot = 23\n", "external consumer")
    assert_true(find(run_sdk(root, [vm, "--no-native", "main.bbc"], true), "disabled") >= 0, "native opt-out")
    write_text(root + "/bad.bb", "from vector import dot_product\nprint(dot_product(1e300, 0.0, 1e300, 0.0))\n")
    run_sdk(root, [bb, "build", "bad.bb", "-o", "bad.bbc"], false)
    first = run_sdk(root, [bb, "--module-root", ".", "bad.bbc"], true)
    second = run_sdk(root, [vm, "--module-root", ".", "bad.bbc"], true)
    assert_equal(first, second, "native image diagnostics")
    for message in ["nonfinite dot product", "at vector.dot_product (native)", "bad.bb:2"]
        assert_true(find(first, message) >= 0, "missing native diagnostic")
    assert_true(find(run_sdk(root, [bb, "bad.bb"], true), "nonfinite dot product") >= 0, "source native error")
    pkg = root + "/vector/"
    manifest = pkg + "bluebird.toml"
    write_text(manifest, split(read_text(manifest), "[native]")[0])
    source = pkg + "vector.bb"
    write_text(source, split(read_text(pkg + "vector.bbi"), "\n")[0] +
               "\n    return x1 * x2 + y1 * y2\n" + read_text(source))
    run_sdk(root, [bb, "build", "main.bb", "-o", "pure.bbc"], false)
    for exe in [bb, vm]
        assert_equal(run_sdk(root, [exe, "--no-native", "pure.bbc"], false), "dot = 23\n", "pure source provider")

fn generated_types(fixture)
    root = temp_path(fixture)
    copy_example(root)
    pkg = root + "/vector/"
    manifest = pkg + "bluebird.toml"
    write_text(manifest, replace(read_text(manifest), "source = \"vector.bb\"", ""))
    write_text(pkg + "vector.bbi", "pub fn dot_product(op: callable, x: ref int32) -> none | !ValueError\n")
    generated = run_sdk(root, [bb, "sdk", "generate", "vector"], false)
    for name in ["BB_REF", "BB_CALLABLE", "BB_NONE", "ValueError"]
        assert_true(find(generated, name) >= 0, "missing generated type " + name)
    write_text(root + "/probe.c", generated +
               "\nstatic BBStatus bb_impl_dot_product(BBContext *ctx) { (void)ctx; return BB_PANIC; }\n")
    args = ["cc", "-I", sdk(root, "--include-dir")]
    for flag in split(sdk(root, "--cflags"), " ") { append(args, flag) }
    append(args, "probe.c")
    for flag in split(sdk(root, "--ldflags"), " ") { append(args, flag) }
    append(args, "-o")
    append(args, "probe.so")
    run_sdk(root, args, false)

run_fixtures_or_fail([test_case("SDK layout", layout), test_case("ABI layout guard", abi_guard),
    test_case("provider generation", generation), test_case("zero arity exports", zero_arity),
    test_case("relocated external consumer", consumer), test_case("generated reference and callable types", generated_types)],
    "", setup, teardown)
close_temp(installed)
