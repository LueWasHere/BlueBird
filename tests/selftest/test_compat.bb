from harness import expect_output
from testlib import run_or_fail
from testlib import test_case

fn check_image(name, output)
    path = "tests/compat/" + name + ".bbc"
    expect_output(["build/bluebird", "verify", path], "")
    expect_output(["build/bluebird", path], output)
    expect_output(["build/bbvm", path], output)

fn account() { check_image("account", "BalanceError: insufficient funds\n15\n") }
fn binary_search() { check_image("binary_search", "0 3 -1 -1\n") }
fn catch_iteration() { check_image("catch_iteration", "0\n1\n2\n") }

run_or_fail([test_case("frozen account image", account),
             test_case("frozen binary search image", binary_search),
             test_case("frozen exception iteration image", catch_iteration)], "")
