from harness import invoke
from testenv import run_process
from testenv import temp_dir
from testenv import temp_path
from testenv import close_temp
from testlib import assert_equal
from testlib import assert_true
from testlib import test_case
from testlib import run_fixtures_or_fail
from std.string import trim

repo = trim(string(invoke(["pwd"], 0)["stdout"]))

fn setup(name)
    fixture = temp_dir()
    root = temp_path(fixture)
    invoke(["cp", "--", repo + "/tests/http/cases.bb", root + "/main.bb"], 0)
    invoke(["cp", "--", repo + "/bluebird/packages/http.bb", root + "/http.bb"], 0)
    return fixture

fn teardown(fixture) { close_temp(fixture) }

fn checked(root, exe, args)
    command = [repo + "/build/" + exe]
    for arg in args { append(command, arg) }
    result = run_process(command, root, 10000, 1048576)
    assert_true(not result["timed_out"], "HTTP parser command timed out")
    assert_equal(result["exit_code"], 0, string(result["stderr"]))
    assert_equal(len(result["stderr"]), 0, string(result["stderr"]))
    return string(result["stdout"])

fn messages(fixture)
    root = temp_path(fixture)
    checked(root, "bluebird", ["build", "main.bb", "--release", "--strip"])
    for test in [["bluebird", "main.bb"], ["bluebird", "main.bbc"], ["bbvm", "main.bbc"]]
        assert_equal(checked(root, test[0], ["--no-native", test[1]]), "HTTP cases passed\n", string(test))

run_fixtures_or_fail([test_case("HTTP/1.1 parser messages", messages)], "", setup, teardown)
