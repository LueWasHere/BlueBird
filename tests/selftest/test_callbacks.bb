from harness import invoke
from native_harness import native_command
from testenv import temp_dir
from testenv import temp_path
from testenv import close_temp
from testlib import assert_equal
from testlib import run_fixtures_or_fail
from testlib import test_case
from std.string import trim
from std.string import join
from std.string import split
from std.string import find

repo = trim(string(invoke(["pwd"], 0)["stdout"]))
machine = trim(string(invoke(["uname", "-m"], 0)["stdout"]))
target = "linux-x86_64"
if machine == "aarch64"
    target = "linux-arm64"

manifest = "format = 1\n[module]\nname = \"sample\"\nversion = \"1.0.0\"\n" +
    "interface = \"sample.bbi\"\n[native]\nabi = \"0.1\"\nfunctions = [\"twice\", \"apply\", \"update\", \"remember\", \"resume\", \"pair\", \"text\"]\n" +
    "[native.targets]\n" + target + " = \"lib/sample.so\"\n"
interface = "pub fn twice(x: int32) -> int32\n" +
    "pub fn apply(operation: callable, x: int32) -> int32\n" +
    "pub fn remember(operation: callable, x: ref int32) -> none\n" +
    "pub fn resume() -> int32\n" +
    "pub fn text(operation: callable) -> string\n" +
    "pub fn pair(operation: callable) -> int32\n" +
    "pub fn update(operation: callable, x: ref int32) -> none\n"
imports = "from sample import apply\nfrom sample import twice\nfrom sample import update\n"

fn setup(name)
    fixture = temp_dir()
    root = temp_path(fixture)
    invoke(["mkdir", "-p", root + "/sample/lib"], 0)
    invoke(["cp", repo + "/build/callbacks.so", root + "/sample/lib/sample.so"], 0)
    write_text(root + "/sample/bluebird.toml", manifest)
    write_text(root + "/sample/sample.bbi", interface)
    return fixture

fn teardown(fixture) { close_temp(fixture) }

fn build_source(root, code)
    write_text(root + "/main.bb", code)
    native_command(repo, root, "bluebird", ["build", "main.bb", "-o", "main.bbc"], "", "", "")

fn check(fixture, program, output, error, events)
    root = temp_path(fixture)
    build_source(root, imports + program)
    actual = native_command(repo, root, "bluebird", ["main.bb"], "", error, events)
    assert_equal(actual, output, "source callback")
    for exe in ["bluebird", "bbvm"]
        actual = native_command(repo, root, exe, ["--module-root", root, "main.bbc"], "", error, events)
        assert_equal(actual, output, exe + " callback image")

fn nested(fixture)
    check(fixture, "fn inner(n: int32) -> int32 { return twice(n) }\n" +
        "fn middle(n: int32) -> int32 { return apply(inner, n) + 1 }\n" +
        "print(apply(middle, 20))\n" +
        "print(apply(twice, 21))\n", "41\n" +
        "42\n", "", "CCC")

fn callback_reference(fixture)
    check(fixture, "fn change(x: ref int32) -> none { @x = twice(x) }\n" +
        "x: int32 = 21\n" +
        "r = ref x\n" +
        "update(change, r)\n" +
        "print(x)\n", "42\n", "", "C")

fn callback_recovery(fixture)
    check(fixture, "fn missing(n) { return {}[\"key\"] }\n" +
        "fn handled(n) {\n" +
        "    try { return 1 / n }\n" +
        "    catch e: ZeroDivisionError { return 7 }\n" +
        "}\n" +
        "try { print(apply(missing, 1)) }\n" +
        "catch e: KeyError { print(e.type) }\n" +
        "print(apply(handled, 0))\n" +
        "try { print([][0]) }\n" +
        "catch e: IndexError { print(e.type) }\n",
        "KeyError\n7\nIndexError\n", "", "CC")

fn callback_throw(fixture)
    check(fixture, "fn broken(n) { throw ValueError(\"original\") }\n" +
        "try { apply(broken, 2) }\n" +
        "catch e: ValueError { print(e.message) }\n" +
        "try { apply(twice, -1) }\n" +
        "catch e: Error { print(e.message) }\n" +
        "print(apply(twice, 3))\n", "original\n" +
        "negative\n" +
        "6\n", "", "CCC")

fn inner_handler(fixture)
    check(fixture, "fn safe(n) {\n" +
        "    try { return twice(n) }\n" +
        "    catch e: Error { return 7 }\n" +
        "}\n" +
        "print(apply(safe, -1))\n", "7\n", "", "C")

fn trace(fixture)
    check(fixture, "fn leaf(n) { throw ValueError(\"lost\") }\n" +
        "apply(leaf, 2)", "", "at leaf", "C")

fn callback_panic(fixture)
    check(fixture, "fn fatal(n) { panic \"fatal callback\" }\n" +
        "try { apply(fatal, 1) }\n" +
        "catch e: Error { print(\"caught\") }\n", "", "fatal callback", "C")

fn retained(fixture)
    check(fixture, "from sample import remember\n" +
        "from sample import resume\n" +
        "fn increment(x: ref int32) -> none { @x = x + 1 }\n" +
        "fn setup() {\n" +
        "    x: int32 = 40\n" +
        "    r = ref x\n" +
        "    remember(increment, r)\n" +
        "}\n" +
        "setup()\n" +
        "print(resume())\n", "42\n", "", "")

fn multiple_args(fixture)
    check(fixture, "from sample import pair\n" +
        "fn add(a: int32, b: int32) -> int32 { return a + b }\n" +
        "print(pair(add))\n", "42\n", "", "")

fn return_root(fixture)
    check(fixture, "from sample import text\n" +
        "fn greeting() -> string { return \"callback\" + \" result\" }\n" +
        "print(text(greeting))\n", "callback result\n", "", "")

fn repeat_events(count)
    events = []
    for i in 0..count { append(events, "C") }
    return events

fn depth(fixture)
    check(fixture, "fn loop(n) { return apply(loop, n) }\n" +
        "apply(loop, 1)", "", "native callback depth exceeded", join(repeat_events(64), ""))

fn nested_panic(fixture)
    check(fixture, "fn fatal(n) { panic \"stop here\" }\n" +
        "fn forward(n) { return apply(fatal, n) }\n" +
        "apply(forward, 0)\n", "", "stop here", "CC")

fn invalid_handles(fixture)
    root = temp_path(fixture)
    build_source(root, "from sample import pair\nfn add(x,y) { return x+y }\npair(add)")
    args = ["--module-root", root, "main.bbc"]
    native_command(repo, root, "bluebird", args, "invalid", "local handle", "")
    native_command(repo, root, "bluebird", args, "noncallable", "expected callable", "")

fn signature(fixture)
    for pair in [["zero() { return 3 }", "argument count"],
        ["zero(x) -> none {}", "none"], ["zero(x: ref int32) { return x }", "reference"]]
        check(fixture, "fn " + pair[0] + "\nprint(apply(zero, 1))", "", pair[1], "C")

fn documented(fixture)
    root = temp_path(fixture)
    page = read_text(repo + "/docs/extensions/runtime.md")
    snippets = split(page, "```bluebird\n")
    assert_equal(len(snippets), 3, "runtime callback examples")
    signature = split(snippets[1], "```")[0]
    assert_equal(find(interface, signature) >= 0, true, "callback signature")
    build_source(root, split(snippets[2], "```")[0])
    assert_equal(native_command(repo, root, "bluebird", ["main.bb"], "", "", "C"), "42\n", "documented source")
    assert_equal(native_command(repo, root, "bbvm", ["--module-root", root, "main.bbc"], "", "", "C"), "42\n", "documented image")

fn equivalent_provider(fixture)
    code = "fn inner(x: int32) -> int32 { return twice(x) }\nprint(apply(inner, 21))"
    check(fixture, code, "42\n", "", "C")
    root = temp_path(fixture)
    write_text(root + "/sample/bluebird.toml", split(manifest, "[native]")[0] + "source = \"sample.bb\"\n")
    write_text(root + "/sample/sample.bbi", "pub fn twice(x: int32) -> int32\n" +
        "pub fn apply(operation: callable, x: int32) -> int32\n" +
        "pub fn update(operation: callable, x: ref int32) -> none\n")
    write_text(root + "/sample/sample.bb", "pub fn twice(x: int32) -> int32 { return x * 2 }\n" +
        "pub fn apply(operation: callable, x: int32) -> int32 { return operation(x) }\n" +
        "pub fn update(operation: callable, x: ref int32) -> none { operation(x) }\n")
    build_source(root, imports + code)
    assert_equal(native_command(repo, root, "bluebird", ["main.bb"], "", "", ""), "42\n", "BlueBird provider source")
    assert_equal(native_command(repo, root, "bbvm", ["main.bbc"], "", "", ""), "42\n", "BlueBird provider image")

run_fixtures_or_fail([test_case("documented callback", documented),
    test_case("equivalent BlueBird provider", equivalent_provider),
    test_case("nested", nested),
    test_case("reference", callback_reference),
    test_case("recovery across callbacks", callback_recovery),
    test_case("throw", callback_throw),
    test_case("inner handler", inner_handler),
    test_case("trace", trace),
    test_case("panic", callback_panic),
    test_case("retained", retained),
    test_case("multiple args", multiple_args),
    test_case("return root", return_root),
    test_case("depth", depth),
    test_case("nested panic", nested_panic),
    test_case("invalid handles", invalid_handles),
    test_case("signature", signature)], "", setup, teardown)
