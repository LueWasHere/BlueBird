from bbvm_vectors import valid_vectors
from bbvm_vectors import invalid_vectors
from bbvm_vectors import execution_vectors
from bbvm_vectors import heap_vectors
from bbvm_vectors import heap_pressure
from bbvm_vectors import packed_vectors
from harness import expect_output
from harness import invoke
from testenv import temp_dir
from testenv import temp_path
from testenv import close_temp
from testlib import assert_binary_fixture
from testlib import assert_equal
from testlib import assert_true
from testlib import run_fixtures_or_fail
from testlib import test_case
from testlib import write_binary_fixture
from std.string import find

fn setup(name) { return temp_dir() }
fn teardown(fixture) { close_temp(fixture) }

fn verify_vectors(fixture)
    path = temp_path(fixture) + "/vector.bbc"
    valid = valid_vectors()
    invalid = invalid_vectors()
    assert_equal(len(valid), 9, "valid vector count")
    assert_equal(len(invalid), 384, "invalid vector count")
    names = {}
    for vectors in [valid, invalid]
        for item in vectors
            name = item[0]
            names[name] = true
    assert_equal(len(names), len(valid) + len(invalid), "duplicate vector name")
    for item in valid
        write_binary_fixture(path, item[1])
        expect_output(["build/bluebird", "verify", path], "")
    for item in invalid
        write_binary_fixture(path, item[1])
        result = invoke(["build/bluebird", "verify", path], 1)
        assert_equal(len(result["stdout"]), 0, item[0])
        assert_true(find(string(result["stderr"]), "BBVM: byte ") >= 0, item[0])
    for vectors in [valid, invalid]
        for item in vectors
            if item[0] == "print" or item[0] == "global-dest" or item[0] == "handler-pc" or item[0] == "join" or item[0] == "none-result" or item[0] == "late-opcode"
                assert_binary_fixture("tests/bytecode/" + item[0] + ".bbc", item[1], 2048)
    print(len(valid), "valid and", len(invalid), "malformed generated vectors")

fn execute_vectors(fixture)
    path = temp_path(fixture) + "/vector.bbc"
    execution = execution_vectors()
    assert_equal(len(execution), 37, "execution vector count")
    heap = heap_vectors()
    assert_equal(len(heap), 30, "heap vector count")
    for item in heap { append(execution, item) }
    for item in execution
        write_binary_fixture(path, item[1])
        expect_output(["build/bluebird", "verify", path], "")
        for exe in ["build/bluebird", "build/bbvm"]
            if len(item[3]) == 0 { expect_output([exe, path], string(item[2])) }
            else
                result = invoke([exe, path], 1)
                assert_equal(result["stdout"], item[2], item[0])
                assert_true(find(string(result["stderr"]), item[3]) >= 0, item[0])
    write_binary_fixture(path, heap_pressure())
    for exe in ["build/bluebird", "build/bbvm"]
        expect_output([exe, path], "42\n")
    print(len(execution), "generated execution and heap vectors")

fn verify_packed_vectors(fixture)
    path = temp_path(fixture) + "/packed.bbc"
    for item in packed_vectors()
        write_binary_fixture(path, item[1])
        for exe in ["build/bluebird", "build/bbvm"]
            if len(item[3]) == 0 { expect_output([exe, path], item[2]) }
            else
                result = invoke([exe, path], 1)
                assert_equal(len(result["stdout"]), 0, item[0])
                assert_true(find(string(result["stderr"]), item[3]) >= 0, item[0])


run_fixtures_or_fail([test_case("generated verifier vectors", verify_vectors),
    test_case("generated execution vectors", execute_vectors),
    test_case("packed names and dynamic operands", verify_packed_vectors)], "", setup, teardown)
