from harness import expect_output
from harness import invoke
from harness import diagnostic_position
from testenv import list_files
from testenv import temp_dir
from testenv import temp_path
from testenv import close_temp
from testenv import run_process
from testlib import assert_equal
from testlib import assert_true
from testlib import test_case
from testlib import write_binary_fixture
from testlib import run_fixtures_or_fail
from std.string import split
from std.string import find
from std.collections import contains

fn setup(name) { return temp_dir() }
fn teardown(fixture) { close_temp(fixture) }

fn diagnose(path, output, reason, location)
    result = invoke(["build/bluebird", path], 1)
    assert_equal(result["stdout"], bytes(output), "unexpected stdout: " + path)
    diagnostic_position(path, string(result["stderr"]), reason, location)

fn verify_case(path, output, reason)
    if len(reason) == 0 { expect_output(["build/bluebird", path], output) }
    else { diagnose(path, output, reason, []) }

fn originals(fixture)
    root = "tests/original"
    expected = []
    for row in split(read_text(root + "/SHA256SUMS"), "\n")
        if len(row) > 0 { append(expected, split(row, "  ")[1]) }
    names = list_files(root, ".bb")
    assert_equal(len(names), len(expected), "original example count")
    for name in names
        assert_true(contains(expected, name), "unexpected original example")
    checksums = run_process(["sha256sum", "-c", "SHA256SUMS"], root, 10000, 1048576)
    assert_equal(checksums["exit_code"], 0, "original example checksum changed")
    verify_case(root + "/00_minimal.bb", "ok\n", "")
    verify_case(root + "/01_indentsVbraces.bb", "indent\nbraces\n", "")
    verify_case(root + "/02_autoSemicolons.bb", "one\ntwo\nthree\n", "")
    verify_case(root + "/03_none_reinforcement.bb", "pong\n", "")
    verify_case(root + "/04_scoping.bb", "inner 10\nouter 0\n", "")
    verify_case(root + "/05_refVcopy.bb", "A\nB\nY\nZ\n", "")
    verify_case(root + "/06_mutVimut.bb", "", "immutable binding")
    verify_case(root + "/09_datatypes.bb", "", "")

    diagnose(root + "/07_class_staticVinstance.bb", "", "unexpected character", [2, 8])
    diagnose(root + "/08_inheritance_override.bb", "", "unexpected character", [2, 8])
    diagnose(root + "/10_fib.bb", "", "expected error type", [1, 39])
    diagnose(root + "/99_testAll.bb", "", "unexpected character", [18, 8])

fn example_cases()
    return [["00_minimal.bb", "ok\n", ""],
            ["01_indentsVbraces.bb", "indent\nbraces\n", ""],
            ["02_autoSemicolons.bb", "one\ntwo\nthree\n", ""],
            ["03_none_reinforcement.bb", "pong\n", ""],
            ["04_scoping.bb", "inner 10\nouter 0\n", ""],
            ["05_refVcopy.bb", "A\nB\nY\nZ\n", ""],
            ["06_mutVimut.bb", "", "immutable binding"],
            ["07_class_staticVinstance.bb", "static-like\nn=5\n", "instance required"],
            ["08_inheritance_override.bb", "base\nbase\n…and sub\n", ""],
            ["09_datatypes.bb", "2147483647 1.00002 A hello false true\n", ""],
            ["10_fib.bb", "55\n7540113804746346429\n7540113804746346429\n", ""],
            ["99_testAll.bb", "...\nFoo\nBar!\nBar!\nz\ny\nz\ntrue! What does mine say?\n", ""]]

fn integration_cases(fixture)
    verify_case("tests/integration/classes.bb", "animal\nMax: woof\n1 0 dog\nMax: woof\n2 Max\nMax: woof\n2\n", "")
    verify_case("tests/integration/typed_errors.bb", "InputError bad input\nValueError value\nError text\ngone\nlocal\n", "")
    verify_case("tests/regression/object_roots.bb", "alive!\n", "")
    verify_case("tests/integration/strings.bb", "BlueBird: {x} = 8\none\ntwo it's a\"b \\\n[4, 5]\n", "")
    verify_case("tests/regression/escaping.bb", "11 8 10\nalive\n", "")
    verify_case("tests/integration/collections.bb", "[4, 5, 3] [1, 2]\nfirst 11\nsecond 20\n2\n2 4\n2 3\ndone\n", "")
    verify_case("tests/integration/numbers.bb", "-128 32767 65535 18446744073709551615\n-9223372036854775808 42 3 " + "false\n0.375 -200 18446744073709551615\n", "")
    verify_case("tests/integration/operators.bb", "14 20 -2 -1 2\ntrue true\nfalse true\nbluebird 8\n[1, [2, three], tr" + "ue] three 3 0\n", "")
    verify_case("tests/integration/errors.bb", "5 1\ninner: expected positive\nresumed\n", "")
    verify_case("tests/regression/heap_roots.bb", "live! 2 operand! 3 frame\ncaught\n", "")
    verify_case("tests/integration/functions.bb", "55\n8\n7\ntrue\nfalse\ntrue\ntrue\n", "")
    verify_case("benchmarks/fib.bb", "2971215073\n", "")
    verify_case("tests/integration/mixed.bb", "1\n4\n9\n1\n2\n9\n", "")
    verify_case("tests/regression/typed_alias.bb", "", "out of range")

fn locations(fixture)
    path = temp_path(fixture) + "/bad example.bb"
    cases = [["x = 1\r\n\tprint(\"ok\", $)\r\n", "unexpected character", 2, 17],
             ["print(\"oops)", "unterminated string", 1, 7],
             ["\n   ### open\n", "unterminated block comment", 2, 4],
             ["print(1 + 2\n", "expected ')'", 1, 12],
             ["for i in 0..1 {\n    print(i)", "expected '}'", 2, 13],
             ["print(f\"abc {missing}\")", "undefined variable", 1, 14],
             ["print(\"🐦\", unknown)", "undefined variable", 1, 13],
             ["x: Bogus = 1", "unknown type", 1, 4],
             ["fn f(n) {\n    return 10 / n\n}\nf(0)", "division by zero", 2, 15],
             ["x = 2; panic ValueError(\"stop\")", "panic: stop", 1, 8],
             ["try {\n    throw InputError(\"no\")\n} catch e: OtherError {}", "uncaught throw", 2, 5]]
    for item in cases
        write_text(path, item[0])
        diagnose(path, "", item[1], [item[2], item[3]])

fn examples(fixture)
    root = "bluebird/examples"
    paths = list_files(root, ".bb")
    cases = example_cases()
    assert_equal(len(paths), len(cases), "current example count")
    for item in cases
        assert_true(contains(paths, item[0]), "missing current example")
        verify_case(root + "/" + item[0], item[1], item[2])

    probe = temp_path(fixture) + "/probe.bb"
    source = read_text(root + "/09_datatypes.bb")
    write_text(probe, source + "\nprint(Uint32(42), Ufloat32(0.5), bool(0))\n")
    expect_output(["build/bluebird", probe], "2147483647 1.00002 A hello false true\n42 0.5 false\n")

    source = read_text(root + "/10_fib.bb")
    write_text(probe, source + "\nfor n in 0..94 { print(fib_naive(n), fib_idiomatic(n)) }\n" +
               "for n in 0..13 { print(fib_rec(n)) }\n")
    fib = [Uint64(0), Uint64(1)]
    while len(fib) < 94
        n = len(fib)
        append(fib, fib[n - 1] + fib[n - 2])
    expected = "55\n7540113804746346429\n7540113804746346429\n"
    for val in fib { expected = expected + f"{val} {val}\n" }
    for i in 0..13 { expected = expected + f"{fib[i]}\n" }
    expect_output(["build/bluebird", probe], expected)

    source = read_text(root + "/99_testAll.bb")
    log = "...\nFoo\nBar!\nBar!\nz\ny\nz\ntrue! What does mine say?\n"
    write_text(probe, source + "\ndoggy.speak()\ndoggy.speak_name()\nprint(PrivatesAndPublics().pubValue)\n")
    expect_output(["build/bluebird", probe], log + "Woof!\nDog\nsome value\n")
    invalid = [["Dog.speak_name()", "instance required"], ["Dog()", "wrong argument count"],
               ["whine(true)", "type mismatch"], ["cantTouchMe = \"\"", "immutable binding"]]
    for item in invalid
        write_text(probe, source + "\n" + item[0] + "\n")
        output = log
        if item[1] == "immutable binding" { output = "" }
        diagnose(probe, output, item[1], [])

fn readme_fibonacci(fixture)
    page = read_text("README.md")
    cases = [[0, "0"], [1, "1"], [2, "1"], [10, "55"], [47, "2971215073"],
             [92, "7540113804746346429"], [93, "12200160415121876738"], [94, ""]]
    for name in ["fib_naive", "fib_idiomatic"]
        source = read_text("tests/readme/" + name + ".bb")
        assert_true(find(page, "```bluebird\n" + source + "\nprint(" + name + "(10))\n```") >= 0,
                    "Fibonacci fixture differs from README")
        for item in cases
            path = temp_path(fixture) + "/" + name + "_" + string(item[0]) + ".bb"
            write_binary_fixture(path, bytes(source + "\nprint(" + name + "(" + string(item[0]) + "))\n"))
            if item[0] == 94 { diagnose(path, "", "ValueError", []) }
            else { expect_output(["build/bluebird", path], item[1] + "\n") }

run_fixtures_or_fail([test_case("original example snapshot", originals), test_case("current examples", examples),
    test_case("integration and regression output", integration_cases), test_case("diagnostic locations", locations),
    test_case("README Fibonacci bounds", readme_fibonacci)], "", setup, teardown)
