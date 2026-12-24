from testlib import assert_true
from testlib import run_or_fail
from testlib import test_case
fn bad() { assert_true(false, "expected failure") }
fn good() { assert_true(true, "unreachable failure") }
run_or_fail([test_case("bad", bad), test_case("good", good)], "")
