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
from std.string import split
from std.string import trim
from std.string import find
from std.string import starts_with
from std.string import ends_with

fn setup(name) { return temp_dir() }
fn teardown(fixture) { close_temp(fixture) }

fn invoke(args, cwd)
    result = run_process(args, cwd, 10000, 1048576)
    assert_true(not result["timed_out"], "cross-compiler command timed out")
    return result

fn peers(a, b, label)
    assert_equal(a["exit_code"], b["exit_code"], label + ": exit status")
    assert_equal(a["stdout"], b["stdout"], label + ": stdout")
    assert_equal(a["stderr"], b["stderr"], label + ": stderr")

fn binary_path(name)
    result = invoke(["printenv", name], "")
    assert_equal(result["exit_code"], 0, "missing " + name)
    path = trim(string(result["stdout"]))
    assert_true(len(path) > 0 and path[0] == "/", name + " must be an absolute build directory")
    return path

fn command(bin, exe, args, stdlib, cwd)
    cmd = ["env", "BLUEBIRD_STDLIB=" + stdlib, bin + "/" + exe]
    for item in args { append(cmd, item) }
    return invoke(cmd, cwd)

fn trace(stderr)
    frames = []
    for line in split(stderr, "\n")
        if starts_with(line, "  at ")
            append(frames, split(line, " (")[0])
    return frames

fn after(text, delimiter)
    offset = find(text, delimiter)
    assert_true(offset >= 0, "missing diagnostic delimiter")
    tail = ""
    for i in (offset + len(delimiter))..len(text) { tail = tail + text[i] }
    return tail

fn compare_runtime_error(direct, compiled, label)
    source = string(direct["stderr"])
    image = string(compiled["stderr"])
    source_line = split(source, "\n")[0]
    image_line = split(image, "\n")[0]
    message = after(source_line, ": error: ")
    detail = after(after(image_line, ", pc "), ": ")
    assert_equal(split(detail, " [example.bb:")[0], message, label + ": error message")
    frames = trace(image)
    assert_true(len(frames) > 0, label + ": missing trace")
    source_frames = trace(source)
    assert_equal(len(frames), len(source_frames), label + ": trace depth")
    for i in 0..len(frames) { assert_equal(frames[i], source_frames[i], label + ": trace frame") }

fn compare_program(path, cwd, gcc, clang, stdlib)
    data = read_binary_fixture(path, 1048576)
    if ends_with(path, "readme/fib_naive.bb") { data = data + bytes("\nprint(fib_naive(93))\n") }
    if ends_with(path, "readme/fib_idiomatic.bb") { data = data + bytes("\nprint(fib_idiomatic(93))\n") }
    source = cwd + "/example.bb"
    artifact = cwd + "/example.bbc"
    invoke(["rm", "-f", "--", artifact], cwd)
    write_binary_fixture(source, data)
    direct_a = command(gcc, "bluebird", ["example.bb"], stdlib, cwd)
    direct_b = command(clang, "bluebird", ["example.bb"], stdlib, cwd)
    peers(direct_a, direct_b, path + " source")
    assert_true(direct_a["exit_code"] == 0 or direct_a["exit_code"] == 1, path + ": unexpected source exit")
    assert_equal(invoke(["test", "!", "-e", artifact], cwd)["exit_code"], 0, path + ": source wrote an image")
    for flags in [[], ["--strip"], ["--release"], ["--release", "--strip"]]
        args = ["build", "example.bb"]
        for flag in flags { append(args, flag) }
        label = path + " " + string(flags)
        write_binary_fixture(source, data)
        invoke(["rm", "-f", "--", artifact], "")
        build_a = command(gcc, "bluebird", args, stdlib, cwd)
        original = bytes([])
        if build_a["exit_code"] == 0 { original = read_binary_fixture(artifact, 1048576) }
        invoke(["rm", "-f", "--", artifact], "")
        build_b = command(clang, "bluebird", args, stdlib, cwd)
        peers(build_a, build_b, label + " build")
        invoke(["rm", "--", source], "")
        if build_a["exit_code"] == 0
            newer = read_binary_fixture(artifact, 1048576)
            assert_equal(original, newer, label + ": bytecode bytes")
            # Exercise the transferred GCC image independently with both hosts.
            write_binary_fixture(artifact, original)
            for exe in ["bluebird", "bbvm"]
                a = command(gcc, exe, ["example.bbc"], stdlib, cwd)
                b = command(clang, exe, ["example.bbc"], stdlib, cwd)
                peers(a, b, label + " " + exe)
                assert_equal(a["exit_code"], direct_a["exit_code"], label + ": compiled exit")
                assert_equal(a["stdout"], direct_a["stdout"], label + ": compiled stdout")
                if direct_a["exit_code"] == 1 { compare_runtime_error(direct_a, a, label) }
        else
            peers(build_a, direct_a, label + " rejected source")
            assert_equal(invoke(["test", "!", "-e", artifact], cwd)["exit_code"], 0, label + ": rejected image exists")

fn run_matrix(fixture)
    gcc = binary_path("BB_GCC_BUILD")
    clang = binary_path("BB_CLANG_BUILD")
    cwd = temp_path(fixture)
    pwd = invoke(["pwd"], "")
    stdlib = trim(string(pwd["stdout"])) + "/bluebird/std"
    all_tests = invoke(["find", "tests", "-type", "f", "-name", "*.bb", "-print"], "")
    examples = invoke(["find", "bluebird/examples", "-maxdepth", "1", "-type", "f", "-name", "*.bb", "-print"], "")
    assert_equal(all_tests["exit_code"], 0, "cannot enumerate test sources")
    assert_equal(examples["exit_code"], 0, "cannot enumerate example sources")
    count = 0
    for path in split(string(all_tests["stdout"] + examples["stdout"]), "\n")
        if len(path) == 0 { continue }
        compare_program(path, cwd, gcc, clang, stdlib)
        count = count + 1
    assert_true(count > 0, "empty cross-compiler corpus")
    print(count, "programs matched across GCC and Clang in four build profiles")

run_fixtures_or_fail([test_case("cross-compiler corpus", run_matrix)], "", setup, teardown)
