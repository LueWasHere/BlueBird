from bbvm_vectors import signed_immediate_image
from testlib import read_binary_fixture
from std.string import split
from std.string import trim
from std.string import starts_with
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
    for index in 0..len(execution)
        item = execution[index]
        write_binary_fixture(path, item[1])
        expect_output(["build/bluebird", "verify", path], "")
        for exe in ["build/bluebird", "build/bbvm"]
            args = [exe, path]
            if index >= 37 { args = ["env", "BBVM_GC_STRESS=1", exe, path] }
            if len(item[3]) == 0 { expect_output(args, string(item[2])) }
            else
                result = invoke(args, 1)
                assert_equal(result["stdout"], item[2], item[0])
                assert_true(find(string(result["stderr"]), item[3]) >= 0, item[0])
    write_binary_fixture(path, heap_pressure())
    for exe in ["build/bluebird", "build/bbvm"]
        expect_output(["env", "-u", "BBVM_GC_STRESS", exe, path], "42\n")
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


fn le(data, position, width)
    value = 0
    for i in 0..width { value = value * 256 + data[position + width - 1 - i] }
    return value

fn vector_integrity(fixture)
    root = temp_path(fixture)
    path = root + "/vector.bbc"
    valid = valid_vectors()
    invalid = invalid_vectors()
    # Sorting decimal byte lists through the host keeps duplicate detection
    # independent of the VM's dictionary behavior for binary keys.
    fingerprints = open(root + "/vectors", "w")
    golden = bytes([])
    for item in valid
        data = item[1]
        if item[0] == "print" { golden = data }
        assert_equal(le(data, 16, 4), 32, item[0])
        assert_equal(le(data, 20, 4), 0, item[0])
        assert_equal(le(data, 24, 8), len(data), item[0])
        count = le(data, 12, 4)
        offset = 32 + 24 * count
        for i in 0..count
            section = 32 + 24 * i
            assert_equal(le(data, section + 8, 8), offset, item[0])
            offset = offset + le(data, section + 16, 8)
        assert_equal(offset, len(data), item[0])
        fingerprints.write(string(list(data)) + "\n")
        write_binary_fixture(path, data)
        for exe in ["build/bluebird", "build/bbvm"] { expect_output([exe, path], "42\n") }
    assert_equal(len(golden), 298, "frozen image length")
    cut = 0
    for item in invalid
        data = item[1]
        fingerprints.write(string(list(data)) + "\n")
        if starts_with(item[0], "cut-")
            assert_equal(len(data), cut, item[0])
            for i in 0..cut { assert_equal(data[i], golden[i], item[0]) }
            cut = cut + 1
        write_binary_fixture(path, data)
        for verb in ["disasm", "inspect"]
            result = invoke(["build/bluebird", verb, path], 1)
            assert_equal(len(result["stdout"]), 0, item[0])
        for exe in ["build/bluebird", "build/bbvm"]
            result = invoke([exe, path], 1)
            assert_equal(len(result["stdout"]), 0, item[0])
    fingerprints.close()
    assert_equal(cut, len(golden), "all truncations")
    duplicates = invoke(["sh", "-ec", "LC_ALL=C sort \"$1\" | uniq -d", "duplicates", root + "/vectors"], 0)
    assert_equal(len(duplicates["stdout"]), 0, "duplicate fixture bytes")
    destination = root + "/keep.bba"
    write_text(destination, "original")
    invoke(["build/bluebird", "disasm", path, "-o", destination], 1)
    assert_equal(read_text(destination), "original", "invalid image overwrote output")
    write_binary_fixture(path, golden)
    invoke(["build/bluebird", "disasm", path, "-o", path], 1)
    assert_binary_fixture(path, golden, 2048)

fn parse_listing(path)
    names = {}
    listing = string(invoke(["build/bluebird", "disasm", path], 0)["stdout"])
    targets = []
    labels = {}
    for line in split(listing, "\n")
        if starts_with(line, ".function ")
            for name in targets { assert_equal(labels[name], true, name) }
            targets = []
            labels = {}
        if starts_with(line, ":L") { labels[line] = true }
        if starts_with(line, "    ") and len(line) > 4 and find("ABCDEFGHIJKLMNOPQRSTUVWXYZ", line[4]) >= 0
            instruction = split(trim(line), " ")[0]
            names[instruction] = true
            if instruction == "JMP" or instruction == "JT" or instruction == "JF"
                words = split(trim(split(line, ";")[0]), " ")
                append(targets, words[len(words) - 1])
    for name in targets { assert_equal(labels[name], true, name) }
    return [listing, names]

fn listings(fixture)
    root = temp_path(fixture)
    path = root + "/listing.bbc"
    names = {}
    for group in [valid_vectors(), execution_vectors(), heap_vectors()]
        for item in group
            write_binary_fixture(path, item[1])
            parsed = parse_listing(path)
            listing = parsed[0]
            for op in parsed[1] { names[op] = true }
            if item[0] == "constant-15" { assert_true(find(listing, "\"a\\x00b\"") >= 0, item[0]) }
            if item[0] == "optional"
                summary = invoke(["build/bluebird", "inspect", path], 0)["stdout"]
                assert_true(find(string(summary), "UNKNOWN") >= 0, item[0])
            if item[0] == "escape" { assert_true(find(listing, "RET_REF &0") >= 0, item[0]) }
    for stem in ["dynamic_add", "dynamic_each", "../integration/classes", "../integration/typed_errors",
        "../programs/nested_receiver", "global"]
        invoke(["build/bluebird", "build", "tests/bytecode/" + stem + ".bb", "-o", path], 0)
        parsed = parse_listing(path)
        for op in parsed[1] { names[op] = true }
    expected = "NOP RET_NONE RET RET_REF RESET MOV STORE_GLOBAL LINK_GLOBAL ADD SUB MUL DIV MOD " +
        "NEG POS ADD_DYNAMIC EQ NE LT LE GT GE NOT JMP JT JF CALL INVOKE CLASS NEW " +
        "GET SET BASE SUPER BORROW_FIELD BORROW_RECEIVER LIST DICT INDEX PUT APPEND LEN KEYS " +
        "SNAPSHOT PUT_REF APPEND_REF REF WRITE REBIND_REF ERROR THROW PANIC CAST FORMAT CONCAT SERVICE"
    ops = split(expected, " ")
    actual = []
    for name in names { append(actual, name) }
    assert_equal(len(names), len(ops), "opcode count: " + string(actual))
    for op in ops { assert_equal(names[op], true, op) }
    destination = root + "/listing.bba"
    for flags in [[], ["--strip"]]
        args = ["build/bluebird", "build", "tests/integration/typed_errors.bb", "-o", path]
        for flag in flags { append(args, flag) }
        invoke(args, 0)
        data = invoke(["build/bluebird", "disasm", path], 0)["stdout"]
        invoke(["build/bluebird", "disasm", path, "-o", destination], 0)
        assert_binary_fixture(destination, data, 1048576)
        listing = string(data)
        for marker in [".catch fn0", "\"InputError\""] { assert_true(find(listing, marker) >= 0, marker) }
        for marker in [".file ", ".loc ", ".symbol "]
            assert_equal(find(listing, marker) >= 0, len(flags) == 0, marker)
        summary = string(invoke(["build/bluebird", "inspect", path], 0)["stdout"])
        assert_true(find(summary, "InputError bad input") < 0, "inspect executed program")
        marker = "debug present"
        if len(flags) > 0 { marker = "debug absent" }
        assert_true(find(summary, marker) >= 0, marker)
    write_binary_fixture(path, signed_immediate_image())
    assert_true(find(string(invoke(["build/bluebird", "disasm", path], 0)["stdout"]), "MOV @0, #-1") >= 0,
        "signed immediate rendering")

fn roundtrip(fixture)
    root = temp_path(fixture)
    source = root + "/main.bb"
    path = root + "/main.bbc"
    baselines = [
    ["dynamic_add", 0, "bluebird 7\n" +
        "20\n" +
        "newnew\n" +
        "caught oops oops!\n"],
    ["dynamic_each", 0, "first\n" +
        "second\n" +
        "a\n" +
        "b\n" +
        "10\n" +
        "20\n" +
        "x\n" +
        "y\n"],
    ["stress", 0, "42\n"],
    ["print", 0, "42\n"],
    ["none", 0, "42\n"],
    ["escape", 0, "Value: 1\n" +
        "Value: 2\n" +
        "Value: 3\n" +
        "Value: 20\n"],
    ["../integration/functions", 0, "55\n" +
        "8\n" +
        "7\n" +
        "true\n" +
        "false\n" +
        "true\n" +
        "true\n"],
    ["../integration/classes", 0, "animal\n" +
        "Max: woof\n" +
        "1 0 dog\n" +
        "Max: woof\n" +
        "2 Max\n" +
        "Max: woof\n" +
        "2\n"],
    ["../integration/typed_errors", 0, "InputError bad input\n" +
        "ValueError value\n" +
        "Error text\n" +
        "gone\n" +
        "local\n"],
    ["panic", 1, ""],
    ["entry", 0, "2\n" +
        "3\n"],
    ["global", 0, "11\n" +
        "21 21\n" +
        "[2, 3]\n"],
    ["conversions", 0, "-128 255 32767 65535\n" +
        "-2 4294967295 1 18446744073709551615\n" +
        "false true A [1, 2]\n" +
        "1.5 2 3 4\n"]]
    for item in baselines
        for flags in [[], ["--strip"]]
            write_binary_fixture(source, read_binary_fixture("tests/bytecode/" + item[0] + ".bb", 1048576))
            status = item[1]
            output = bytes(item[2])
            direct = invoke(["build/bluebird", source], status)
            assert_equal(direct["stdout"], output, item[0])
            args = ["build/bluebird", "build", source, "-o", path]
            for flag in flags { append(args, flag) }
            invoke(args, 0)
            previous = read_binary_fixture(path, 1048576)
            invoke(["rm", "--", path], 0)
            invoke(args, 0)
            assert_binary_fixture(path, previous, 1048576)
            invoke(["rm", "--", source], 0)
            invoke(["build/bluebird", "verify", path], 0)
            debug = false
            for i in 0..le(previous, 12, 4)
                if le(previous, le(previous, 16, 4) + 24 * i, 4) == 8 { debug = true }
            assert_equal(debug, len(flags) == 0, item[0])
            for exe in ["build/bluebird", "build/bbvm"]
                result = invoke([exe, path], status)
                assert_equal(result["stdout"], output, item[0])
                if status == 1
                    for err in [direct["stderr"], result["stderr"]]
                        assert_true(find(string(err), "fatal sentinel") >= 0, "panic message")
                        assert_true(find(string(err), "ValueError") >= 0, "panic type")

run_fixtures_or_fail([test_case("generated verifier vectors", verify_vectors),
    test_case("generated execution vectors", execute_vectors),
    test_case("packed names and dynamic operands", verify_packed_vectors),
    test_case("fixture integrity and rejection before effects", vector_integrity),
    test_case("listing opcode and metadata coverage", listings), test_case("source and bytecode roundtrips", roundtrip)], "", setup, teardown)
