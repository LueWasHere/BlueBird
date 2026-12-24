from harness import invoke
from testenv import run_process
from testlib import assert_equal
from testlib import assert_true
from std.string import find

pub fn copy_extension(repo, root, name)
    invoke(["cp", "-R", "--", repo + "/tests/extensions/" + name, root + "/" + name], 0)
    invoke(["cp", "--", repo + "/build/" + name + ".so", root + "/" + name + "/" + name + ".so"], 0)

pub fn native_command(repo, root, exe, args, mode, error, events)
    marker = root + "/events"
    invoke(["rm", "-f", "--", marker], 0)
    cmd = ["env", "BBVM_GC_STRESS=1", "BB_TEST_MARKER=" + marker, "BB_TEST_PROVIDER=" + mode,
           repo + "/build/" + exe]
    for arg in args { append(cmd, arg) }
    result = run_process(cmd, root, 10000, 1048576)
    assert_true(not result["timed_out"], "native runner timed out")
    stderr = string(result["stderr"])
    code = 0
    if len(error) > 0 { code = 1 }
    assert_equal(result["exit_code"], code, stderr)
    assert_true(find(stderr, "Sanitizer") < 0 and find(stderr, "runtime error:") < 0, stderr)
    if len(error) > 0
        assert_true(len(stderr) > 0 and (error == "*" or find(stderr, error) >= 0), "missing native diagnostic: " + stderr)
        assert_equal(len(result["stdout"]), 0, "unexpected native output")
    else { assert_equal(stderr, "", "unexpected native diagnostic") }
    exists = run_process(["test", "-f", marker], root, 1000, 1024)
    actual = ""
    if exists["exit_code"] == 0 { actual = read_text(marker) }
    assert_equal(actual, events, "unexpected provider lifecycle")
    return string(result["stdout"])
