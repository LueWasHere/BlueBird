from testlib import test_case
from testlib import assert_true
from testlib import assert_equal
from testlib import assert_close
from testlib import assert_bytes_equal
from testlib import expect_error
from testlib import run_tests
from testlib import run_or_fail

fn throws()
    throw ValueError("bad input")

fn far()
    assert_close(1.0, 1.5, 0.1, "outside tolerance")

fn good()
    assert_close(0.1 + 0.2, 0.3, 0.000001, "rounding")
    expect_error("TestError", far)
    assert_true(true, "unexpected")
    assert_equal(2 + 3, 5, "integer addition")
    assert_bytes_equal(bytes([0, 255]), bytes([0, 255]), "packed bytes")
    expect_error("ValueError", throws)

fn bad()
    assert_true(false, "broken assumption")

fn mismatch()
    assert_bytes_equal(bytes("a"), bytes("b"), "different bytes")

fn wrong_error()
    expect_error("IOError", throws)

fn no_error()
    expect_error("ValueError", good)

fn escaped()
    throw TestError(string(bytes([65, 10, 66, 13, 67, 9, 68, 27, 69, 0, 70, 92, 71])))

fn skipped()
    panic TestError("filter failed")

cases = [test_case("unit good", good), test_case("unit bad", bad),
         test_case("unit bytes", mismatch), test_case("unit wrong error", wrong_error),
         test_case("unit no error", no_error), test_case("unit exception", throws),
         test_case("unit escaped", escaped), test_case("other skipped", skipped)]
result = run_tests(cases, "unit ")
print(result["passed"], result["failed"], result["skipped"])
empty = run_tests(cases, "no match")
print(empty["passed"], empty["failed"], empty["skipped"])
run_or_fail([test_case("clean", good)], "")
