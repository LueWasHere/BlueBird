from testlib import assert_equal
from testlib import test_case
from testlib import run_fixtures_or_fail
fn setup(name)
    n: int32 = 0
    return ref n

fn body(n: ref int32)
    @n = n + 10
    throw ValueError("body interrupted")

fn teardown(n: ref int32)
    assert_equal(n, 10, "lost the reference fixture")
    print("teardown", n)

run_fixtures_or_fail([test_case("ref", body)], "", setup, teardown)
