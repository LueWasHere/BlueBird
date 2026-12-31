from harness import expect_output
from harness import invoke
from std.string import find
from std.string import split
from std.string import starts_with
from std.string import join
from testenv import temp_dir
from testenv import temp_path
from testenv import close_temp
from testlib import assert_equal
from testlib import assert_true
from testlib import read_binary_fixture
from testlib import write_binary_fixture
from testlib import test_case
from testlib import run_fixtures_or_fail

fn setup(name) { return temp_dir() }
fn teardown(fixture) { close_temp(fixture) }

fn rejects_image(path)
    for args in [["build/bluebird", "verify", path], ["build/bluebird", "disasm", path],
                 ["build/bluebird", path], ["build/bbvm", path]]
        result = invoke(args, 1)
        assert_equal(len(result["stdout"]), 0, "invalid image produced output: " + path)
        assert_true(len(result["stderr"]) > 0, "invalid image had no diagnostic: " + path)

fn frozen_malformed(fixture)
    for name in ["global-dest", "handler-pc", "join", "late-opcode", "none-result"]
        rejects_image("tests/bytecode/" + name + ".bbc")

fn golden(fixture)
    path = "tests/bytecode/print.bbc"
    expect_output(["build/bluebird", "verify", path], "")
    listing = string(invoke(["build/bluebird", "inspect", path], 0)["stdout"])
    for marker in ["BBVM 0.1", "298 bytes", "3 instructions"]
        assert_true(find(listing, marker) >= 0, marker)
    code = ""
    for line in split(listing, "\n")
        if starts_with(line, "CODE")
            tokens = []
            for token in split(line, " ")
                if len(token) > 0 { append(tokens, token) }
            code = join(tokens, " ")
    assert_equal(code, "CODE 6 272 22 required", "golden CODE section")
    expect_output(["build/bluebird", "disasm", path], string(read_binary_fixture("tests/bytecode/print.bba", 65536)))
    expect_output(["build/bluebird", path], "42\n")
    expect_output(["build/bbvm", path], "42\n")

fn prefix(data, end)
    octets = []
    for i in 0..end
        append(octets, data[i])
    return bytes(octets)

fn truncated(fixture)
    data = read_binary_fixture("tests/bytecode/print.bbc", 65536)
    path = temp_path(fixture) + "/sample.bbc"
    for cut in [0, 1, 4, 7, 15, 31, 32, 63, len(data) - 1]
        write_binary_fixture(path, prefix(data, cut))
        rejects_image(path)

fn recovery_feature(fixture)
    root = temp_path(fixture)
    src = root + "/recover.bb"
    path = root + "/recover.bbc"
    for item in [["{}[\"x\"]", "KeyError", "missing dictionary key"],
                 ["[][0]", "IndexError", "index out of range"],
                 ["int32(\"x\")", "ValueError", "invalid numeric conversion"],
                 ["int8(128)", "OverflowError", "out of range"],
                 ["1/0", "ZeroDivisionError", "division by zero"]]
        write_text(src, "try { print(" + item[0] + ") }\ncatch e { print(e.type) }\n")
        invoke(["build/bluebird", "build", src, "-o", path], 0)
        data = list(read_binary_fixture(path, 65536))
        assert_equal(data[8], 10, "recovery and checks features")
        for exe in ["build/bluebird", "build/bbvm"]
            expect_output([exe, path], item[1] + "\n")
        # Same code and exception table, with the legacy feature word.
        data[8] = 0
        write_binary_fixture(path, bytes(data))
        for exe in ["build/bluebird", "build/bbvm"]
            result = invoke([exe, path], 1)
            assert_equal(len(result["stdout"]), 0, "legacy fault caught")
            assert_true(find(string(result["stderr"]), item[2]) >= 0, "legacy diagnostic")
        data[8] = 3
        write_binary_fixture(path, bytes(data))
        rejects_image(path)

fn checked_profile(fixture)
    root = temp_path(fixture)
    src = root + "/checked.bb"
    path = root + "/checked.bbc"
    for item in [["print(int64(\"0.99999999999999999\"))","1\n"],
                 ["class C\n    init(flag)\n        if flag { this.x = 1 }\nc = C(false)\nprint(1)","1\n"],
                 ["for n in 0..1 { print(n) }",""],
                 ["print(contains([true, 1], 1))",""]]
        write_text(src,item[0] + "\n")
        invoke(["build/bluebird","build",src,"-o",path],0)
        data = list(read_binary_fixture(path,65536))
        data[8] = data[8] - 8
        write_binary_fixture(path,bytes(data))
        if item[1] == ""
            rejects_image(path)
        else
            for exe in ["build/bluebird","build/bbvm"]
                expect_output([exe,path],item[1])

fn pairs_feature(fixture)
    path = temp_path(fixture) + "/pairs.bbc"
    invoke(["build/bluebird","build","tests/programs/dict_pairs.bb","-o",path],0)
    data = list(read_binary_fixture(path,65536))
    assert_equal(data[8],14,"pairs, recovery and checks features")
    data[8] = 10
    write_binary_fixture(path,bytes(data))
    rejects_image(path)

fn profiles(fixture)
    root = temp_path(fixture)
    image = root + "/image.bbc"
    for source in ["tests/bytecode/print.bb", "tests/bytecode/conversions.bb", "tests/bytecode/entry.bb",
                   "tests/bytecode/dynamic_add.bb", "tests/bytecode/dynamic_each.bb",
                   "tests/programs/binary_local_rhs.bb", "tests/programs/loop_dead_iterator.bb",
                   "tests/programs/loop_ref_reset.bb", "tests/programs/error_recovery.bb",
                   "tests/programs/dict_pairs.bb","tests/programs/exact_casts.bb","tests/programs/inline_refs.bb",
                   "tests/programs/dict_helpers.bb","tests/programs/search_mixed.bb"]
        direct = invoke(["build/bluebird", source], 0)
        for flags in [[], ["--strip"], ["--release"], ["--release", "--strip"]]
            args = ["build/bluebird", "build", source, "-o", image]
            for flag in flags { append(args, flag) }
            invoke(args, 0)
            expect_output(["build/bluebird", "verify", image], "")
            for exe in ["build/bluebird", "build/bbvm"]
                expect_output([exe, image], string(direct["stdout"]))

run_fixtures_or_fail([test_case("frozen malformed images", frozen_malformed), test_case("golden disassembly", golden),
    test_case("checked operations and legacy behavior",checked_profile),
    test_case("dictionary pair feature", pairs_feature),
    test_case("recovery feature and legacy faults", recovery_feature),
    test_case("truncated images", truncated), test_case("source and three runner parity", profiles)],
    "", setup, teardown)
