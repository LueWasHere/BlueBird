from bbvm_vectors import callable_vectors
from bbvm_vectors import large_callable_image
from harness import invoke
from testenv import run_process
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

repo = trim(string(invoke(["pwd"], 0)["stdout"]))

fn setup(name) { return temp_dir() }
fn teardown(fixture) { close_temp(fixture) }

fn command(root, exe, args, error)
    cmd = ["env", "BBVM_GC_STRESS=1", repo + "/build/" + exe]
    for arg in args { append(cmd, arg) }
    result = run_process(cmd, root, 10000, 1048576)
    assert_true(not result["timed_out"], "callable command timed out")
    stderr = string(result["stderr"])
    status = 0
    if len(error) > 0 { status = 1 }
    assert_equal(result["exit_code"], status, stderr)
    if status == 1 { assert_true(find(stderr, error) >= 0, stderr) }
    return string(result["stdout"])

fn check(fixture, source, expected, error)
    root = temp_path(fixture)
    write_text(root + "/app.bb", source)
    assert_equal(command(root, "bluebird", ["app.bb"], error), expected, "callable source")
    for options in [[], ["--strip"], ["--embed-source"]]
        args = ["build", "app.bb"]
        for flag in options { append(args, flag) }
        command(root, "bluebird", args, "")
        data = read_binary_fixture(root + "/app.bbc", 1048576)
        assert_equal(data[4], 0, "BBVM major")
        assert_equal(data[5], 0, "BBVM major high byte")
        assert_equal(data[6], 2, "BBVM minor")
        assert_equal(data[7], 0, "BBVM minor high byte")
        command(root, "bluebird", args, "")
        assert_equal(read_binary_fixture(root + "/app.bbc", 1048576), data, "repeatable image")
        command(root, "bluebird", ["verify", "app.bbc"], "")
        assert_true(find(command(root, "bluebird", ["inspect", "app.bbc"], ""), "BBVM 0.2") >= 0, "callable image profile")
        asm = command(root, "bluebird", ["disasm", "app.bbc"], "")
        for token in [".bbvm 0.2", "LOAD_FUNCTION", "CALL_INDIRECT"]
            assert_true(find(asm, token) >= 0, token)
        for exe in ["bbvm", "bluebird"]
            assert_equal(command(root, exe, ["app.bbc"], error), expected, exe)

fn wire_vectors(fixture)
    root = temp_path(fixture)
    path = root + "/app.bbc"
    vectors = callable_vectors()
    assert_equal(len(vectors), 25, "callable vector count")
    for item in vectors
        write_binary_fixture(path, item[1])
        if len(item) == 2 { command(root, "bluebird", ["verify", "app.bbc"], "BBVM") }
        else
            command(root, "bluebird", ["verify", "app.bbc"], "")
            for exe in ["bbvm", "bluebird"]
                assert_equal(command(root, exe, ["app.bbc"], ""), item[2], item[0])
    write_binary_fixture(path, large_callable_image())
    command(root, "bluebird", ["verify", "app.bbc"], "")
    for exe in ["bbvm", "bluebird"]
        assert_equal(command(root, exe, ["app.bbc"], ""), "<entry>\n", "large callable image")

fn higher_order(fixture)
    check(fixture, "fn twice(x: int32) -> int32 { return x * 2 }\n" +
        "fn apply(op: callable, n: int32) -> int32 { return op(n) }\n" +
        "fn choose() -> callable { return twice }\n" +
        "f: callable = choose()\n" +
        "ops = [f, twice]\n" +
        "g = ops[1]\n" +
        "print(apply(f, 21), g(4))\n" +
        "fn via_global(n) { return f(n) }\n" +
        "print(via_global(8))\n", "42 8\n16\n", "")

fn imports(fixture)
    write_text(temp_path(fixture) + "/helper.bb", "pub fn inc(x) { return x + 1 }")
    check(fixture, "from helper import inc\nfrom std.math import gcd\n" +
        "f = inc\n" +
        "g = gcd\n" +
        "print(f(9), g(10, 15))\n", "10 5\n", "")

fn discard_and_catch(fixture)
    check(fixture, "fn boom() -> none | !ValueError { throw ValueError(\"caught\") }\n" +
        "fn log() -> none { print(\"log\") }\n" +
        "f = log\n" +
        "f()\n" +
        "f = boom\n" +
        "try { f() }\n" +
        "catch e: ValueError { print(e.message) }\n", "log\ncaught\n", "")

fn class_and_reference(fixture)
    check(fixture, "class Item { fn read() { return 9 } }\n" +
        "Alias = Item\n" +
        "item = Alias()\n" +
        "fn make(n) { value = n; return ref value }\n" +
        "f = make\n" +
        "r = f(4)\n" +
        "@r = 7\n" +
        "print(item.read(), r)\n", "9 7\n", "")

fn collection_update_after_indirect_reference_return(fixture)
    check(fixture, "fn make(n) { items = [n, n + 1]; return ref items }\n" +
        "make_ref = make\n" +
        "r = make_ref(3)\n" +
        "append(r, 5)\n" +
        "@r = [9]\n", "", "expected reference")

fn prepared_collection_argument_snapshot(fixture)
    check(fixture, "fn change(items: ref list) { @items[0] = 9; return 0 }\n" +
        "fn first(items: list, ignored) { return items }\n" +
        "items: list = [1, 2]\n" +
        "alias = ref items\n" +
        "f = first\n" +
        "print(f(alias, change(alias)), items)\n", "[1, 2] [9, 2]\n", "")

fn snapshot_and_recursion(fixture)
    check(fixture, "fn plus(n) { return n + 1 }\n" +
        "fn minus(n) { return n - 1 }\n" +
        "f = plus\n" +
        "fn change() { global f = minus; return 10 }\n" +
        "print(f(change()), f(10))\n" +
        "fn factorial(self: callable, n: int32)\n" +
        "    if n == 0 { return 1 }\n" +
        "    return n * self(self, n - 1)\n" +
        "print(factorial(factorial, 5))\n", "11 9\n120\n", "")

fn branch_targets(fixture)
    check(fixture, "fn one(x) { return x }\n" +
        "fn two(x, y) { return x + y }\n" +
        "fn choose(flag)\n" +
        "    f = two\n" +
        "    if flag { f = one }\n" +
        "    return f(42)\n" +
        "print(choose(true))\n", "42\n", "")

fn postfix(fixture)
    check(fixture, "fn add(n) { return n + 1 }\n" +
        "fn make() -> callable { return add }\n" +
        "ops = [add]\n" +
        "names = {\"add\": add}\n" +
        "print(make()(3), ops[0](4), names[\"add\"](5), (add)(6))\n" +
        "ops[0](1)\n", "4 5 6 7\n", "")

fn runtime_errors(fixture)
    for item in [["fn target(n) { return n }", "f()", "wrong argument count"],
        ["fn target() -> none {}", "print(f())", "none"],
        ["fn target(n: int8) { return n }", "f(200)", "out of range"],
        ["fn target() {}", "f = [1][0]\nf()", "callable"]]
        check(fixture, item[0] + "\nfn dispatch(f) {\n" + item[1] + "\n}\ndispatch(target)", "", item[2])

fn enforcement(fixture)
    root = temp_path(fixture)
    for source in ["f: callable = 1", "fn f() {}\nx: callable = f\nx = 1",
        "fn f() {}\nx = callable(f)", "fn f() {}\nprint(f + 1)"]
        write_text(root + "/app.bb", source)
        command(root, "bluebird", ["app.bb"], "error:")

fn typed_operand_error(fixture)
    root = temp_path(fixture)
    write_text(root + "/app.bb", "left: string = \"left\"\nprint(\"before\")\nprint(left - 1)\n")
    error = "arithmetic type mismatch: string and int64"
    assert_equal(command(root, "bluebird", ["app.bb"], error), "before\n", "source runs before fault")
    command(root, "bluebird", ["build", "app.bb"], "")
    for exe in ["bluebird", "bbvm"]
        assert_equal(command(root, exe, ["app.bbc"], error), "before\n", "image runs before fault")

fn legacy_and_example(fixture)
    root = temp_path(fixture)
    for source in ["class Item {}\nAlias = Item\nitem = Alias()", "fn add(x) { return x+1 }\nprint(add(4))"]
        write_text(root + "/app.bb", source)
        command(root, "bluebird", ["build", "app.bb"], "")
        assert_true(find(command(root, "bluebird", ["inspect", "app.bbc"], ""), "BBVM 0.1") >= 0, "legacy image profile")
    write_text(root + "/app.bb", read_text(repo + "/bluebird/examples/functions/apply.bb"))
    assert_equal(command(root, "bluebird", ["app.bb"], ""), "42\n10\n", "function example")

fn shadowed_default(fixture)
    root = temp_path(fixture)
    write_text(root + "/app.bb", "fn identity(n) { return n }\nfn invoke(sum: callable) { return sum(12) }\n" +
        "count = 7\nprint(count, invoke(identity))\n")
    result = run_process(["env", "BLUEBIRD_STDLIB=" + root + "/missing",
        repo + "/build/bluebird", "app.bb"], root, 10000, 1048576)
    assert_equal(result["exit_code"], 0, string(result["stderr"]))
    assert_equal(string(result["stdout"]), "7 12\n", "shadowed default requires no stdlib")

run_fixtures_or_fail([test_case("wire vectors", wire_vectors),
    test_case("higher order", higher_order),
    test_case("imports", imports),
    test_case("discard and catch", discard_and_catch),
    test_case("class and reference", class_and_reference),
    test_case("collection update after indirect reference return", collection_update_after_indirect_reference_return),
    test_case("prepared collection argument snapshot", prepared_collection_argument_snapshot),
    test_case("snapshot and recursion", snapshot_and_recursion),
    test_case("branch targets", branch_targets),
    test_case("postfix", postfix),
    test_case("runtime errors", runtime_errors),
    test_case("enforcement", enforcement),
    test_case("typed operand error", typed_operand_error),
    test_case("legacy and example", legacy_and_example),
    test_case("shadowed default", shadowed_default)], "", setup, teardown)
