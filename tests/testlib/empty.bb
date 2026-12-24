from testlib import run_or_fail
from testlib import test_case
fn unselected() { panic TestError("filter failed") }
run_or_fail([test_case("available", unselected)], "missing")
