from runtime_trace import compare_runtime_error
from testenv import run_process
from testenv import temp_dir
from testenv import temp_path
from testenv import close_temp
from testlib import assert_equal
from testlib import assert_binary_fixture
from testlib import assert_true
from testlib import read_binary_fixture
from testlib import write_binary_fixture
from testlib import run_fixtures_or_fail
from testlib import test_case
from std.string import split
from std.string import trim
from std.string import ends_with
from std.string import find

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
    canonical = invoke(["realpath", "-e", "--", path], "")
    assert_equal(canonical["exit_code"], 0, name + " cannot be resolved")
    return trim(string(canonical["stdout"]))

fn binary_identity(bin, exe)
    result = invoke(["stat", "-Lc", "%d:%i", "--", bin + "/" + exe], "")
    assert_equal(result["exit_code"], 0, "missing cross-compiler binary " + bin + "/" + exe)
    return result["stdout"]

fn command(bin, exe, args, stdlib, cwd)
    cmd = ["env", "BLUEBIRD_STDLIB=" + stdlib, bin + "/" + exe]
    for item in args { append(cmd, item) }
    result = invoke(cmd, cwd)
    stderr = string(result["stderr"])
    assert_true(find(stderr, "Sanitizer") < 0 and find(stderr, "runtime error:") < 0, stderr)
    return result

fn capture(settings, result, key, label)
    mode = settings["mode"]
    if mode == "pair" { return }
    prefix = settings["snapshot"] + "/" + key
    if mode == "record"
        write_text(prefix + ".status", string(result["exit_code"]))
        write_binary_fixture(prefix + ".out", result["stdout"])
        write_binary_fixture(prefix + ".err", result["stderr"])
    else
        assert_equal(string(result["exit_code"]), read_text(prefix + ".status"), label + ": exit status")
        assert_binary_fixture(prefix + ".out", result["stdout"], 1048576)
        assert_binary_fixture(prefix + ".err", result["stderr"], 1048576)

fn compare_program(path, key, cwd, settings, stdlib)
    first = settings["first"]
    mode = settings["mode"]
    data = read_binary_fixture(path, 1048576)
    if ends_with(path, "readme/fib_naive.bb") { data = data + bytes("\nprint(fib_naive(93))\n") }
    if ends_with(path, "readme/fib_idiomatic.bb") { data = data + bytes("\nprint(fib_idiomatic(93))\n") }
    source = cwd + "/example.bb"
    artifact = cwd + "/example.bbc"
    invoke(["rm", "-f", "--", artifact], cwd)
    write_binary_fixture(source, data)
    direct_a = command(first, "bluebird", ["example.bb"], stdlib, cwd)
    if mode == "pair"
        direct_b = command(settings["second"], "bluebird", ["example.bb"], stdlib, cwd)
        peers(direct_a, direct_b, path + " source")
    else { capture(settings, direct_a, key + ".source", path) }
    assert_true(direct_a["exit_code"] == 0 or direct_a["exit_code"] == 1, path + ": unexpected source exit")
    assert_equal(invoke(["test", "!", "-e", artifact], cwd)["exit_code"], 0, path + ": source wrote an image")
    profiles = [[], ["--strip"], ["--release"], ["--release", "--strip"]]
    for profile in 0..len(profiles)
        flags = profiles[profile]
        entry = key + "." + string(profile)
        args = ["build", "example.bb"]
        for flag in flags { append(args, flag) }
        label = path + " " + string(flags)
        write_binary_fixture(source, data)
        invoke(["rm", "-f", "--", artifact], "")
        build_a = command(first, "bluebird", args, stdlib, cwd)
        original = bytes([])
        if build_a["exit_code"] == 0 { original = read_binary_fixture(artifact, 1048576) }
        else { assert_equal(invoke(["test", "!", "-e", artifact], cwd)["exit_code"], 0, label + ": rejected image exists") }
        if mode == "pair"
            invoke(["rm", "-f", "--", artifact], "")
            build_b = command(settings["second"], "bluebird", args, stdlib, cwd)
            peers(build_a, build_b, label + " build")
        else { capture(settings, build_a, entry + ".build", label) }
        invoke(["rm", "--", source], "")
        if build_a["exit_code"] == 0
            if mode == "pair"
                newer = read_binary_fixture(artifact, 1048576)
                assert_equal(original, newer, label + ": bytecode bytes")
            else
                stored = settings["snapshot"] + "/" + entry + ".bbc"
                if mode == "record" { write_binary_fixture(stored, original) }
                else
                    transferred = read_binary_fixture(stored, 1048576)
                    assert_equal(original, transferred, label + ": bytecode bytes")
                    original = transferred
            # Run the reference image with the source copy removed.
            write_binary_fixture(artifact, original)
            for exe in ["bluebird", "bbvm"]
                a = command(first, exe, ["example.bbc"], stdlib, cwd)
                if mode == "pair"
                    b = command(settings["second"], exe, ["example.bbc"], stdlib, cwd)
                    peers(a, b, label + " " + exe)
                else { capture(settings, a, entry + "." + exe, label + " " + exe) }
                assert_equal(a["exit_code"], direct_a["exit_code"], label + ": compiled exit")
                assert_equal(a["stdout"], direct_a["stdout"], label + ": compiled stdout")
                if direct_a["exit_code"] == 1 { compare_runtime_error(direct_a, a, label, "example.bb") }
        else
            peers(build_a, direct_a, label + " rejected source")
            assert_equal(invoke(["test", "!", "-e", artifact], cwd)["exit_code"], 0, label + ": rejected image exists")

fn configuration(repo)
    env = invoke(["printenv", "BB_SNAPSHOT_MODE"], "")
    if env["exit_code"] == 0 and len(trim(string(env["stdout"]))) > 0
        mode = trim(string(env["stdout"]))
        assert_true(mode == "record" or mode == "compare", "BB_SNAPSHOT_MODE must be record or compare")
        directory = invoke(["printenv", "BB_SNAPSHOT_DIR"], "")
        assert_equal(directory["exit_code"], 0, "missing BB_SNAPSHOT_DIR")
        snapshot = trim(string(directory["stdout"]))
        assert_true(len(snapshot) > 0 and snapshot[0] == "/", "BB_SNAPSHOT_DIR must be absolute")
        if mode == "record"
            result = invoke(["mkdir", "--", snapshot], "")
            assert_equal(result["exit_code"], 0, "snapshot must be a new directory: " + string(result["stderr"]))
        return {"mode": mode, "snapshot": snapshot, "first": repo + "/build"}
    gcc = binary_path("BB_GCC_BUILD")
    clang = binary_path("BB_CLANG_BUILD")
    assert_true(gcc != clang, "GCC and Clang must use separate build directories")
    for exe in ["bluebird", "bbvm"]
        assert_true(binary_identity(gcc, exe) != binary_identity(clang, exe),
            "GCC and Clang resolve to the same " + exe + " executable")
    return {"mode": "pair", "first": gcc, "second": clang}

fn run_matrix(fixture)
    cwd = temp_path(fixture)
    pwd = invoke(["pwd"], "")
    repo = trim(string(pwd["stdout"]))
    settings = configuration(repo)
    stdlib = repo + "/bluebird/std"
    paths = invoke(["sh", "-ec", "{ find tests -type f -name '*.bb'; find bluebird/examples -maxdepth 1 -type f -name '*.bb'; } > \"$1\"; LC_ALL=C sort \"$1\"", "corpus", cwd + "/paths"], "")
    assert_equal(paths["exit_code"], 0, "cannot enumerate test sources")
    corpus = string(paths["stdout"])
    mode = settings["mode"]
    if mode == "compare"
        assert_equal(read_text(settings["snapshot"] + "/corpus.txt"), corpus, "snapshot corpus does not match")
    count = 0
    for path in split(corpus, "\n")
        if len(path) == 0 { continue }
        compare_program(path, string(count), cwd, settings, stdlib)
        count = count + 1
    assert_true(count > 0, "empty cross-compiler corpus")
    if mode == "record" { write_text(settings["snapshot"] + "/corpus.txt", corpus) }
    if mode == "pair" { print(count, "programs matched across GCC and Clang in four build profiles") }
    elif mode == "record" { print(count, "programs recorded in four build profiles") }
    else { print(count, "programs matched the snapshot in four build profiles") }

run_fixtures_or_fail([test_case("portable bytecode corpus", run_matrix)], "", setup, teardown)
