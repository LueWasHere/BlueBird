from harness import diagnostic_position
from harness import expect_output
from harness import invoke
from testenv import list_files
from testlib import assert_equal
from testlib import assert_true
from testlib import test_case
from testlib import run_or_fail
from std.string import split
from std.string import starts_with
from std.string import find

fn right(text, offset)
    result = ""
    for i in offset..len(text)
        result = result + text[i]
    return result

fn positives()
    names = list_files("tests/programs", ".bb")
    assert_true(len(names) > 0, "no positive corpus files")
    for name in names
        path = "tests/programs/" + name
        expected = ""
        for line in split(read_text(path), "\n")
            if starts_with(line, "# out: ") { expected = expected + right(line, 7) + "\n" }
        assert_true(len(expected) > 0, "missing expected output: " + path)
        expect_output(["build/bluebird", path], expected)
    print(len(names), "positive corpus files")

fn negatives()
    names = list_files("tests/rejects", ".bb")
    assert_true(len(names) > 0, "no reject corpus files")
    for name in names
        path = "tests/rejects/" + name
        header = split(read_text(path), "\n")[0]
        assert_true(starts_with(header, "# error: ") and len(header) > 9, "missing expected error: " + path)
        result = invoke(["build/bluebird", path], 1)
        assert_equal(len(result["stdout"]), 0, "unexpected stdout: " + path)
        diagnostic_position(path, string(result["stderr"]), right(header, 9), [])
    print(len(names), "reject corpus files")

run_or_fail([test_case("program corpus", positives), test_case("diagnostic corpus", negatives)], "")
