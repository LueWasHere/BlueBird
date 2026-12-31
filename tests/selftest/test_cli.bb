from harness import invoke
from runtime_trace import compare_runtime_error
from testenv import run_process
from testenv import temp_dir
from testenv import temp_path
from testenv import close_temp
from testlib import assert_binary_fixture
from testlib import read_binary_fixture
from testlib import write_binary_fixture
from testlib import assert_equal
from testlib import assert_true
from testlib import test_case
from testlib import run_fixtures_or_fail
from std.string import trim
from std.string import find
from std.string import split
from std.string import join
from std.string import starts_with

repo = trim(string(invoke(["pwd"], 0)["stdout"]))

fn setup(name) { return temp_dir() }
fn teardown(fixture) { close_temp(fixture) }

fn dispatch(root, exe, args, status)
    command = ["env", "BBVM_GC_STRESS=1", repo + "/build/" + exe]
    for arg in args { append(command, arg) }
    result = run_process(command, root, 10000, 1048576)
    assert_true(not result["timed_out"], string(command))
    if status < 0 { assert_true(result["exit_code"] > 0 and result["exit_code"] < 126, string(result["stderr"])) }
    else { assert_equal(result["exit_code"], status, string(args) + ": " + string(result["stderr"])) }
    return result

fn cli(root, args)
    result = dispatch(root, "bluebird", args, 0)
    assert_equal(len(result["stderr"]), 0, string(result["stderr"]))
    return string(result["stdout"])

fn contains(text, marker, expected)
    assert_equal(find(text, marker) >= 0, expected, marker)

fn image(root, name, flags)
    args = ["build", name]
    for option in flags { append(args, option) }
    cli(root, args)

fn commands(fixture)
    root = temp_path(fixture)
    source = root + "/entry.bb"
    write_text(source, "é = 1\n")
    invalid = dispatch(root, "bluebird", ["check", "entry.bb"], 1)
    contains(string(invalid["stderr"]), "unexpected character", true)
    write_text(source, "panic \"left\\tinside\\nright\"\n")
    escaped = dispatch(root, "bluebird", ["entry.bb"], 1)
    contains(string(escaped["stderr"]), "left\\x09inside\\x0aright", true)
    write_text(source, "print(\"ran\")\n")
    assert_equal(cli(root, ["check", "entry.bb"]), "", "check does not execute")
    assert_equal(cli(root, ["check", "--no-native", "entry.bb"]), "", "check with native loading disabled")
    for args in [["verify"], ["verify", "a", "b"], ["--unknown"], ["build", "entry.bb", "-o"],
                 ["build", "entry.bb", "-o", ""], ["build", "entry.bb", "-o", "a", "-o", "b"]]
        dispatch(root, "bluebird", args, 2)
    for name in ["run", "build", "check", "verify", "inspect", "disasm"]
        dispatch(root, "bluebird", [name, "--help"], 0)
    missing = dispatch(root, "bbvm", ["absent.bbc"], 1)
    contains(string(missing["stderr"]), "cannot read image:", true)
    directory = dispatch(root, "bluebird", ["."], 1)
    contains(string(directory["stderr"]), "regular source file", true)
    invoke(["test", "!", "-e", root + "/entry.bbc"], 0)
    assert_equal(cli(root, ["run", "entry.bb"]), "ran\n", "run source")
    for tool in ["bluebird", "bbvm"]
        version = dispatch(root, tool, ["--version"], 0)
        contains(string(version["stdout"]), "BBVM", true)
    dispatch(root, "bbvm", ["--unknown"], 2)
    dispatch(root, "bluebird", ["inspect", "--unknown"], 2)
    image(root, "entry.bb", [])
    invoke(["cp", root + "/entry.bbc", root + "/saved"], 0)
    assert_equal(cli(root, ["run", "saved"]), "ran\n", "image magic without extension")
    assert_equal(cli(root, ["disasm", "saved", "-o", "-"]), cli(root, ["disasm", "saved"]), "listing stdout")
    streamed = dispatch(root, "bluebird", ["build", "entry.bb", "-o", "-"], 0)
    assert_binary_fixture(root + "/entry.bbc", streamed["stdout"], 1048576)

    assert_equal(cli(root, ["run", "entry.bbc"]), "ran\n", "run bytecode")
    write_text(source, "panic \"never executed\"\n")
    assert_equal(cli(root, ["check", "entry.bb"]), "", "check panic source")
    write_text(source, "print(missing)\n")
    bad = dispatch(root, "bluebird", ["check", "entry.bb"], 1)
    contains(string(bad["stderr"]), "undefined variable", true)

fn atomic_build(fixture)
    root = temp_path(fixture)
    source = root + "/bad.bb"
    write_text(source, "print(missing)\n")
    write_text(root + "/existing.bbc", "original")
    dispatch(root, "bluebird", ["build", "bad.bb", "-o", "existing.bbc"], 1)
    assert_equal(read_text(root + "/existing.bbc"), "original", "failed build replaced destination")
    write_text(source, "print(1)\n")
    dispatch(root, "bluebird", ["build", "bad.bb", "-o", "bad.bb"], 1)
    assert_equal(read_text(source), "print(1)\n", "build overwrote source")

fn build_profile(root, source, flags)
    image(root, source, flags)
    result = dispatch(root, "bbvm", ["lib/sample.bbc"], 0)
    assert_equal(string(result["stdout"]), "42\n", "profile execution")
    assert_equal(len(result["stderr"]), 0, string(result["stderr"]))
    return cli(root, ["disasm", "lib/sample.bbc"])

fn debug_profiles(fixture)
    root = temp_path(fixture)
    invoke(["mkdir", root + "/lib"], 0)
    original = "# embed marker\nlocalName = 42\nprint(localName)\n"
    source = "lib/sample.bb"
    write_text(root + "/" + source, original)
    output = "lib/sample.bbc"
    normal = build_profile(root, source, [])
    contains(normal, source, true)
    contains(normal, root, false)
    contains(normal, "embed marker", false)
    assert_equal(normal, build_profile(root, "lib/./sample.bb", []), "normalized path")
    contains(string(read_binary_fixture(root + "/" + output, 1048576)), "embed marker", false)
    contains(build_profile(root, source, ["--absolute-paths"]), root + "/" + source, true)
    cli(root, ["build", repo + "/tests/bytecode/global.bb", "-o", output])
    contains(string(read_binary_fixture(root + "/" + output, 1048576)), repo + "/tests/bytecode", false)
    contains(build_profile(root, source, ["--embed-source"]), "source=%", true)
    contains(string(read_binary_fixture(root + "/" + output, 1048576)), original, true)
    unmapped = build_profile(root, source, ["--no-source-map"])
    contains(unmapped, ".symbol ", true)
    for marker in [".file ", ".loc ", "sample.bb"] { contains(unmapped, marker, false) }
    release = build_profile(root, source, ["--release"])
    contains(release, ".loc ", true)
    contains(release, "#42", true)
    assert_true(release != normal, "release differs from debug")
    assert_equal(release, build_profile(root, source, ["--release"]), "release listing deterministic")
    contains(build_profile(root, source, ["--release", "--embed-source"]), "source=%", true)
    contains(build_profile(root, source, ["--release", "--no-source-map"]), ".loc ", false)
    stripped = build_profile(root, source, ["--strip", "--release"])
    for marker in [".symbol ", ".loc ", "sample.bb", "localName"] { contains(stripped, marker, false) }
    previous = read_binary_fixture(root + "/" + output, 1048576)
    for pair in [["--strip", "--embed-source"], ["--strip", "--no-source-map"],
        ["--no-source-map", "--embed-source"], ["--absolute-paths", "--strip"], ["--absolute-paths", "--no-source-map"]]
        for flags in [pair, [pair[1], pair[0]]]
            dispatch(root, "bluebird", ["build", source, flags[0], flags[1]], -1)
            assert_binary_fixture(root + "/" + output, previous, 1048576)

fn frames(stderr)
    result = []
    for line in split(stderr, "\n")
        if starts_with(line, "  at ") { append(result, line) }
    return result

fn expect_frames(stderr, names)
    trace = frames(stderr)
    assert_equal(len(trace), len(names), stderr)
    for i in 0..len(trace)
        assert_true(starts_with(trace[i], "  at " + names[i] + " ("), trace[i])
    return trace

fn retained_errors(fixture)
    root = temp_path(fixture)
    for item in [["escaped", "escaped_catch_trace", "first", ["first", "<entry>"]],
        ["saved", "delayed_rethrow", "oops 42", ["Box.leaf", "capture", "<entry>"]],
        ["saved", "delayed_rethrow", "oops 42", ["raise_again", "<entry>"]]]
        source = read_text("tests/rejects/" + item[1] + ".bb")
        if item[3][0] == "raise_again" { source = join(split(source, "throw e }"), "throw ValueError(e.message) }") }
        for flags in [[], ["--strip"]]
            write_text(root + "/" + item[0] + ".bb", source)
            image(root, item[0] + ".bb", flags)
            invoke(["rm", "--", root + "/" + item[0] + ".bb"], 0)
            for exe in ["bluebird", "bbvm"]
                err = string(dispatch(root, exe, [item[0] + ".bbc"], 1)["stderr"])
                contains(err, "uncaught throw: " + item[2] + " (ValueError)", true)
                expect_frames(err, item[3])

fn sites(stderr, mapped, thrown)
    trace = expect_frames(stderr, ["leaf", "middle", "<entry>"])
    for i in 0..len(trace)
        contains(trace[i], "trace.bb:" + string(i + 1) + ":", mapped)
        parts = split(trace[i], "pc ")
        assert_equal(len(parts), 2, trace[i])
        pc = split(parts[1], ")")
        assert_equal(len(pc), 2, trace[i])
        assert_equal(pc[1], "", trace[i])
        assert_true(len(pc[0]) > 0, trace[i])
        for digit in bytes(pc[0]) { assert_true(digit >= 48 and digit <= 57, trace[i]) }
    if mapped and thrown { contains(stderr, "trace.bb:1:13", true) }

fn stack_traces(fixture)
    root = temp_path(fixture)
    path = root + "/trace.bb"
    for fault in ["throw ValueError(\"oops\")", "panic \"oops\"", "print(1 / 0)"]
        source = "fn leaf() { " + fault + " }\nfn middle() { try { leaf() } catch e { throw e } }\nmiddle()\n"
        for flags in [[], ["--strip"], ["--no-source-map"], ["--release"]]
            write_text(path, source)
            direct = dispatch(root, "bluebird", ["trace.bb"], 1)
            sites(string(direct["stderr"]), true, starts_with(fault, "throw"))
            image(root, "trace.bb", flags)
            invoke(["rm", "--", path], 0)
            mapped = len(flags) == 0
            if len(flags) > 0 { mapped = flags[0] == "--release" }
            for exe in ["bluebird", "bbvm"]
                result = dispatch(root, exe, ["trace.bbc"], 1)
                sites(string(result["stderr"]), mapped, starts_with(fault, "throw"))
    write_text(path, "fn recurse() { recurse() }\nrecurse()\n")
    err = string(dispatch(root, "bluebird", ["trace.bb"], 1)["stderr"])
    # Count frame lines with awk to avoid building tens of thousands of strings.
    write_text(root + "/trace.stderr", err)
    count = invoke(["awk", "/^  at / { count++ } END { print count }", root + "/trace.stderr"], 0)
    assert_equal(string(count["stdout"]), "64\n", "trace frame limit")
    contains(err, "  at <entry>", true)

fn cast_locations(fixture)
    root = temp_path(fixture)
    path = root + "/fault.bb"
    for expr in ["int8(128)", "Uint64(\"-1\")", "int64(\"4x\")", "int64(1.0e40)", "char(\"xx\")", "Ufloat32(-1.0)"]
        for flags in [[], ["--strip"]]
            write_text(path, "# invalid cast\nprint(" + expr + ")\n")
            contains(string(dispatch(root, "bluebird", ["fault.bb"], 1)["stderr"]), "fault.bb:2:7:", true)
            image(root, "fault.bb", flags)
            invoke(["rm", "--", path], 0)
            for exe in ["bluebird", "bbvm"]
                error = string(dispatch(root, exe, ["fault.bbc"], 1)["stderr"])
                contains(error, "fault.bb:2:7", len(flags) == 0)
                contains(error, "function 0, pc", true)

fn numeric(fixture, expression, output, diagnostic)
    root = temp_path(fixture)
    path = root + "/numeric.bb"
    status = 0
    if len(diagnostic) > 0 { status = 1 }
    for flags in [[], ["--strip"], ["--release"], ["--release", "--strip"]]
        write_text(path, "print(" + expression + ")\n")
        direct = dispatch(root, "bluebird", ["numeric.bb"], status)
        assert_equal(string(direct["stdout"]), output, expression)
        if status == 1 { contains(string(direct["stderr"]), diagnostic, true) }
        image(root, "numeric.bb", flags)
        invoke(["rm", "--", path], 0)
        for exe in ["bluebird", "bbvm"]
            result = dispatch(root, exe, ["numeric.bbc"], status)
            assert_equal(string(result["stdout"]), output, expression)
            if status == 1 { compare_runtime_error(direct, result, expression, "numeric.bb") }

fn numeric_grammar(fixture)
    numeric(fixture, "1.0000000000000002", "1.0000000000000002\n", "")
    numeric(fixture, "5e-324 > 0.0", "true\n", "")
    numeric(fixture, "float32(3.4028235e38) > 0.0", "true\n", "")
    for item in [["Uint64(\" -1\")", "out of range"], ["Uint64(\"\\t-1\")", "out of range"],
        ["int64(\"4x\")", "invalid numeric conversion"], ["int64(\"\")", "invalid numeric conversion"],
        ["Uint64(\"18446744073709551616\")", "integer overflow"], ["int64(\"-9223372036854775809\")", "integer overflow"]]
        numeric(fixture, item[0], "", item[1])
    for value in ["0x1e", "0x10", "0x1.fp3", "0b101", "1_0", "1e+", ".", "1.2.3", "1 ", "+"]
        numeric(fixture, "int64(\"" + value + "\")", "", "invalid numeric conversion")
    numeric(fixture, "int64(\" -1\"), Uint64(\" +42\")", "-1 42\n", "")
    numeric(fixture, "float64(\".25\"), int64(\"+1.2e2\"), float64(\"1.\"), int64(\" -2E-0\")", "0.25 120 1 -2\n", "")

fn warnings(fixture)
    path = temp_path(fixture) + "/warnings.bb"
    write_text(path,"class Counter\n    pub n = 0\n    fn inc() { this.n = this.n + 1 }\n" +
                    "c = Counter()\nfn run() { c.inc() }\nfn maybe(flag) -> int64\n    if flag { return 1 }\n" +
                    "fn main() { run() }\nmain()\n")
    result = invoke(["build/bluebird","check",path],0)
    for message in ["automatic main","may finish without returning","temporary copy"]
        contains(string(result["stderr"]),message,true)
    assert_equal(len(invoke(["build/bluebird",path],0)["stderr"]),0,"warnings during execution")

run_fixtures_or_fail([test_case("check warnings",warnings),test_case("check run and build commands", commands),
    test_case("atomic builds", atomic_build), test_case("debug profiles", debug_profiles),
    test_case("retained exceptions", retained_errors), test_case("mapped and stripped traces", stack_traces),
    test_case("cast fault locations", cast_locations), test_case("numeric string grammar", numeric_grammar)],
    "", setup, teardown)
