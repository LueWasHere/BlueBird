from bbvm_vectors import read_le
from bbvm_vectors import valid_vectors
from bbvm_vectors import invalid_vectors
from harness import expect_output
from harness import invoke
from testenv import temp_dir
from testenv import temp_path
from testenv import close_temp
from testlib import assert_binary_fixture
from testlib import assert_equal
from testlib import run_fixtures_or_fail
from testlib import test_case
from testlib import write_binary_fixture
from std.string import starts_with

fn setup(name) { return temp_dir() }
fn teardown(fixture) { close_temp(fixture) }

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
        assert_equal(read_le(data, 16, 4), 32, item[0])
        assert_equal(read_le(data, 20, 4), 0, item[0])
        assert_equal(read_le(data, 24, 8), len(data), item[0])
        count = read_le(data, 12, 4)
        offset = 32 + 24 * count
        for i in 0..count
            section = 32 + 24 * i
            assert_equal(read_le(data, section + 8, 8), offset, item[0])
            offset = offset + read_le(data, section + 16, 8)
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

run_fixtures_or_fail([test_case("fixture integrity and rejection before effects", vector_integrity)],
    "", setup, teardown)
