from testenv import run_process
from testenv import temp_dir
from testenv import temp_path
from testenv import close_temp
from testlib import assert_equal
from testlib import assert_true
from testlib import read_binary_fixture
from testlib import write_binary_fixture
from testlib import test_case
from testlib import run_fixtures_or_fail
from std.string import find
from std.string import trim

fn setup(name) { return temp_dir() }
fn teardown(fixture) { close_temp(fixture) }

fn setting(name, fallback)
    result = run_process(["printenv", name], "", 1000, 1024)
    if result["exit_code"] != 0 { return fallback }
    return int64(trim(string(result["stdout"])))

fn draw(state: ref int64, bound: int64) -> int64
    @state = (state * 1664525 + 1013904223) % 4294967296
    return (state / 65536) % bound

fn expression(state: ref int64, depth)
    if depth == 0 or draw(state, 5) == 0
        n = draw(state, 7) + 1
        return [string(n), n]
    x = expression(state, depth - 1)
    y = expression(state, depth - 1)
    choice = draw(state, 3)
    op = ["+", "-", "*"][choice]
    gap = [" ", "  ", "\t"][draw(state, 3)]
    value = 0
    if choice == 0 { value = x[1] + y[1] }
    if choice == 1 { value = x[1] - y[1] }
    if choice == 2 { value = x[1] * y[1] }
    return ["(" + x[0] + gap + op + gap + y[0] + ")", value]

fn check(args, output, reject, label)
    result = run_process(args, "", 5000, 1048576)
    assert_true(not result["timed_out"], label + ": timeout")
    code = 0
    if reject { code = 1 }
    assert_equal(result["exit_code"], code, label + ": exit status")
    assert_equal(result["stdout"], bytes(output), label + ": stdout")
    assert_equal(len(result["stderr"]) > 0, reject, label + ": stderr")
    stderr = string(result["stderr"])
    assert_true(find(stderr, "Sanitizer") < 0 and find(stderr, "runtime error:") < 0, label + ": sanitizer failure")

fn seeded(fixture)
    seed = setting("BB_TEST_SEED", 42)
    count = setting("BB_TEST_CASES", 12)
    assert_true(seed >= 0 and count > 0 and count <= 1000, "invalid seeded fixture parameters")
    state: int64 = seed % 4294967296
    rng = ref state
    source = temp_path(fixture) + "/case.bb"
    image = temp_path(fixture) + "/case.bbc"
    for i in 0..count
        expr = expression(rng, 3)
        body = "print(" + expr[0] + ")"
        program = [body, "if true { " + body + " }", "if true\n    " + body][draw(rng, 3)]
        flags = [[], ["--release"], ["--strip"], ["--release", "--strip"]][draw(rng, 4)]
        label = f"seed={seed} case={i}" + " " + string(flags) + " " + program
        output = string(expr[1]) + "\n"
        write_text(source, program + "\n")
        check(["build/bluebird", "check", source], "", false, label)
        check(["build/bluebird", source], output, false, label)
        args = ["build/bluebird", "build", source, "-o", image]
        for flag in flags { append(args, flag) }
        check(args, "", false, label)
        check(["rm", "--", source], "", false, label)
        check(["build/bluebird", "verify", image], "", false, label)
        for exe in ["build/bluebird", "build/bbvm"]
            check([exe, image], output, false, label)
        write_text(source, "print(" + expr[0] + "\n")
        check(["build/bluebird", "check", source], "", true, label)
        data = read_binary_fixture(image, 1048576)
        octets = []
        for j in 0..draw(rng, 11) + 1
            append(octets, data[j])
        write_binary_fixture(image, bytes(octets))
        check(["build/bluebird", "verify", image], "", true, label)
        check(["rm", "--", image], "", false, label)
    print(f"Passed {count} cases with seed {seed}")

run_fixtures_or_fail([test_case("seeded grammar and malformed headers", seeded)], "", setup, teardown)
