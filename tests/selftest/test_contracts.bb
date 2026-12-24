from harness import invoke
from testenv import run_process
from testenv import temp_dir
from testenv import temp_path
from testenv import close_temp
from testlib import assert_equal
from testlib import assert_true
from testlib import run_fixtures_or_fail
from testlib import test_case
from std.string import trim
from std.string import find

repo = trim(string(invoke(["pwd"], 0)["stdout"]))
machine = trim(string(invoke(["uname", "-m"], 0)["stdout"]))
target = "linux-x86_64"
if machine == "aarch64"
    target = "linux-arm64"

manifest = "format = 1\n[module]\nname = \"sample\"\nversion = \"1.0.0\"\n" +
    "interface = \"sample.bbi\"\n[native]\nabi = \"0.1\"\n" +
    "functions = [\"first\", \"bump\", \"problem\"]\n[native.targets]\n" +
    target + " = \"lib/sample.so\"\n"
interface = "pub fn first(x: int32, y: int32) -> int32\n" +
    "pub fn bump(x: ref int32, y: int32) -> int32\npub fn problem() -> none\n"

fn setup(name)
    fixture = temp_dir()
    root = temp_path(fixture)
    invoke(["mkdir", "-p", root + "/sample/lib"], 0)
    invoke(["cp", repo + "/build/contracts.so", root + "/sample/lib/sample.so"], 0)
    write_text(root + "/sample/bluebird.toml", manifest)
    write_text(root + "/sample/sample.bbi", interface)
    return fixture

fn teardown(fixture) { close_temp(fixture) }

fn launch(root, exe, args, error)
    command = ["env", "BBVM_GC_STRESS=1", repo + "/build/" + exe]
    for arg in args { append(command, arg) }
    result = run_process(command, root, 10000, 1048576)
    assert_true(not result["timed_out"], "contract test timed out")
    stderr = string(result["stderr"])
    assert_true(find(stderr, "Sanitizer") < 0 and find(stderr, "runtime error:") < 0, stderr)
    expected = 0
    if error { expected = 1 }
    assert_equal(result["exit_code"], expected, stderr)
    if error
        assert_true(find(stderr, "original (VectorError)") >= 0, stderr)
        assert_true(find(stderr, "at sample.problem (native)") >= 0, stderr)
    return string(result["stdout"])

fn check(fixture, code, output, error)
    root = temp_path(fixture)
    write_text(root + "/main.bb", code)
    assert_equal(launch(root, "bluebird", ["main.bb"], error), output, "contract source")
    for flags in [[], ["--release"], ["--strip"], ["--release", "--strip"]]
        args = ["build", "main.bb", "-o", "main.bbc"]
        for flag in flags { append(args, flag) }
        launch(root, "bluebird", args, false)
        for runner in ["bluebird", "bbvm"]
            actual = launch(root, runner, ["--module-root", root, "main.bbc"], error)
            assert_equal(actual, output, runner + " contract image")

fn snapshot(fixture)
    check(fixture, "fn first(a, b) { return a }\n" +
        "x: int32 = 10\n" +
        "r = ref x\n" +
        "fn mutate() { global x = 20; return 1 }\n" +
        "print(first(r, mutate()))\n", "10\n", false)
    check(fixture, "fn first(a, b) { return a }\n" +
        "x: int32 = 10\n" +
        "r = ref x\n" +
        "fn mutate() { global x = 20; return 1 }\n" +
        "print(first(r, mutate()))\n" +
        "unused = first\n", "10\n", false)

fn indirect(fixture)
    check(fixture, "fn first(a, b) { return a }\n" +
        "x: int32 = 10\n" +
        "r = ref x\n" +
        "fn mutate() { global x = 20; return 1 }\n" +
        "f = first\n" +
        "print(f(r, mutate()))", "10\n", false)

fn native(fixture)
    check(fixture, "from sample import first\n" +
        "from sample import bump\n" +
        "x: int32 = 10\n" +
        "r = ref x\n" +
        "fn mutate() { global x = 20; return 1 }\n" +
        "\n" +
        "print(first(r, mutate()))\n" +
        "x = 10\n" +
        "f = first\n" +
        "print(f(r, mutate()))\n" +
        "x = 10\n" +
        "print(bump(r, mutate()), x)\n", "10\n10\n21 21\n", false)

fn ref_result(fixture)
    check(fixture, "fn first(a, b) { return a }\n" +
        "x: int32 = 10\n" +
        "r = ref x\n" +
        "fn mutate() { global x = 20; return 1 }\n" +
        "fn identity(a: ref int32) { return ref a }\n" +
        "print(first(identity(r), mutate()))\n", "10\n", false)

fn method(fixture)
    check(fixture, "class Holder { fn bump(x: ref int32) -> none { @x = x + 1 } }\n" +
        "obj = Holder()\n" +
        "a: int32 = 1\n" +
        "r = ref a\n" +
        "obj.bump(r)\n" +
        "Holder.bump(r)\n" +
        "print(a)\n", "3\n", false)

fn constructor(fixture)
    check(fixture, "class Counter { init(x: ref int32) { @x = x + 1 } }\n" +
        "a: int32 = 1\n" +
        "r = ref a\n" +
        "obj = Counter(r)\n" +
        "print(a)\n", "2\n", false)

fn inherited(fixture)
    check(fixture, "class Parent { fn bump(x: ref int32) { @x = x + 1 } }\n" +
        "class Child { init { super(Parent) } }\n" +
        "a: int32 = 1\n" +
        "r = ref a\n" +
        "obj = Child()\n" +
        "obj.bump(r)\n" +
        "print(a)\n", "2\n", false)

fn generic(fixture)
    for pattern in ["Error", "VectorError"]
        check(fixture, "from sample import problem\ntry { problem() }\n" +
            "catch e: " + pattern + " { print(e.type, e.message) }", "VectorError original\n", false)

fn rethrow(fixture)
    check(fixture, "from sample import problem\n" +
        "fn relay() {\n" +
        "    try { problem() }\n" +
        "    catch e: Error { throw e }\n" +
        "}\n" +
        "relay()\n", "", true)

fn uncaught(fixture)
    check(fixture, "from sample import problem\n" +
        "problem()", "", true)

run_fixtures_or_fail([test_case("snapshot", snapshot),
    test_case("indirect", indirect),
    test_case("native", native),
    test_case("ref result", ref_result),
    test_case("method", method),
    test_case("constructor", constructor),
    test_case("inherited", inherited),
    test_case("generic", generic),
    test_case("rethrow", rethrow),
    test_case("uncaught", uncaught)], "", setup, teardown)
