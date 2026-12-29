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
from std.string import split
from std.string import find
from std.string import join

repo = trim(string(invoke(["pwd"], 0)["stdout"]))

fn setup(name) { return temp_dir() }
fn teardown(fixture) { close_temp(fixture) }

fn run(root, exe, args)
    cmd = ["env", "BBVM_GC_STRESS=1", repo + "/build/" + exe]
    for arg in args { append(cmd, arg) }
    result = run_process(cmd, root, 25000, 1048576)
    assert_true(not result["timed_out"], string(cmd))
    return result

fn checked(result, status, error)
    stderr = string(result["stderr"])
    assert_equal(result["exit_code"], status, stderr)
    if len(error) == 0 { assert_equal(stderr, "", "unexpected diagnostic") }
    else { assert_true(find(stderr, error) >= 0, stderr) }
    return string(result["stdout"])

fn copy_library(root)
    invoke(["cp", "--", repo + "/build/packages/testlib.bb", root], 0)

fn check_library(fixture, name, output, error)
    root = temp_path(fixture)
    copy_library(root)
    invoke(["cp", "--", "tests/testlib/" + name + ".bb", root + "/main.bb"], 0)
    checked(run(root, "bluebird", ["build", "main.bb", "--release", "--strip"]), 0, "")
    status = 0
    if len(error) > 0 { status = 1 }
    for item in [["bluebird", "main.bb"], ["bluebird", "main.bbc"], ["bbvm", "main.bbc"]]
        assert_equal(checked(run(root, item[0], ["--no-native", item[1]]), status, error), output, string(item))

fn environment(fixture)
    root = temp_path(fixture)
    invoke(["cp", "-R", "--", repo + "/build/packages/testenv", root + "/testenv"], 0)
    outside = root + "/outside"
    invoke(["mkdir", outside], 0)
    write_text(outside + "/keep", "untouched")
    write_text(root + "/main.bb", join(split(read_text("tests/testlib/environment.bb"), "OUTSIDE_PATH"), outside))
    checked(run(root, "bluebird", ["build", "main.bb", "--release", "--strip"]), 0, "")
    for invocation in [["bluebird", "main.bb"], ["bluebird", "--module-root", root, "main.bbc"],
        ["bbvm", "--module-root", root, "main.bbc"]]
        args = []
        for i in 1..len(invocation) { append(args, invocation[i]) }
        lines = split(checked(run(root, invocation[0], args), 0, ""), "\n")
        expected = ["7 false [0, 255] a b;*", "0", "90000 90000", "true", "TestEnvError",
            "ownership checked", "spawn checked", "TestEnvError"]
        assert_equal(len(lines), len(expected) + 3, "environment output lines")
        for i in 0..len(expected) { assert_equal(lines[i + 1], expected[i], "environment output") }
        for temporary in [lines[0], lines[len(lines) - 2]]
            assert_true(len(temporary) > 0 and temporary[0] == "/", "temporary path must be absolute")
            invoke(["test", "!", "-e", temporary], 0)
        assert_equal(read_text(outside + "/keep"), "untouched", "outside file was modified")

fn binary_helpers(fixture)
    root = temp_path(fixture)
    copy_library(root)
    invoke(["cp", "-R", "--", repo + "/build/packages/testenv", root + "/testenv"], 0)
    invoke(["cp", "--", "tests/testlib/binary.bb", root + "/main.bb"], 0)
    assert_equal(checked(run(root, "bluebird", ["main.bb"]), 0, ""), "binary fixtures passed\n", "binary helpers")

fn discovery(fixture)
    root = temp_path(fixture)
    write_text(root + "/test_z.bb", "print(\"last\")\n")
    write_text(root + "/test_a.bb", "print(\"first\")\n")
    write_text(root + "/test_hang.bb", "while true {}\n")
    write_text(root + "/test_fail.bb", "panic TestError(\"intentional\")\n")
    write_text(root + "/helper.bb", "panic TestError(\"not a discovered test\")\n")
    invoke(["ln", "-s", "helper.bb", root + "/test_fake.bb"], 0)
    invoke(["mkdir", root + "/test_directory.bb"], 0)
    checked(run(root, "bluebird", ["test", root, "--filter", "_fake"]), 1, "SKIP ")
    full = checked(run(root, "bluebird", ["test", root, "--timeout-ms", "500"]), 1, "intentional")
    expected = "RUN test_a.bb\nfirst\nPASS test_a.bb\nRUN test_fail.bb\nFAIL test_fail.bb\n" +
        "RUN test_hang.bb\nTIMEOUT test_hang.bb\nRUN test_z.bb\nlast\nPASS test_z.bb\n" +
        "Files: 2 passed, 1 failed, 1 timed out\n"
    assert_equal(full, expected, "discovery order and status")
    selected = checked(run(root, "bluebird", ["test", root, "--filter", "_z"]), 0, "")
    assert_equal(selected, "RUN test_z.bb\nlast\nPASS test_z.bb\nFiles: 1 passed, 0 failed, 0 timed out\n", "filtered cases")
    checked(run(root, "bluebird", ["test", root, "--filter", "absent"]), 1, "no test files matched")
    result = run(root, "bluebird", ["test", root, "--timeout-ms", "0"])
    assert_equal(result["exit_code"], 2, string(result["stderr"]))

fn prepare_nested(root, filename)
    invoke(["cp", "-R", "--", repo + "/build/packages/testenv", root + "/testenv"], 0)
    source = "from testenv import run_process\n" +
        "script = \"sleep 4 & worker=$!; " +
        "awk '{print $1, $22}' /proc/$$/stat /proc/$worker/stat > nested.tmp; mv nested.tmp nested.pids; wait\"\n" +
        "run_process([\"sh\", \"-c\", script], \"\", 6000, 1024)\n"
    write_text(root + "/" + filename, source)

fn assert_nested_reaped(root)
    records = split(trim(read_text(root + "/nested.pids")), "\n")
    assert_equal(len(records), 2, "shell and nested worker both started")
    for record in records
        fields = split(record, " ")
        assert_equal(len(fields), 2, "expected PID and start time")
        pid = fields[0]
        assert_true(int64(pid) > 0, "expected child PID")
        probe = "test ! -e /proc/$1/stat || test \"$(awk '{print $22}' /proc/$1/stat)\" != \"$2\""
        result = run_process(["sh", "-c", probe, "check-child", pid, fields[1]], root, 1000, 1024)
        assert_equal(result["exit_code"], 0, "runner left nested subprocess " + pid)

fn nested_timeout(fixture)
    root = temp_path(fixture)
    prepare_nested(root, "test_nested.bb")
    write_text(root + "/test_z.bb", "write_text(\"later\", \"ran\")\n")
    result = run(root, "bluebird", ["test", ".", "--timeout-ms", "1000"])
    output = checked(result, 1, "")
    assert_true(find(output, "TIMEOUT test_nested.bb") >= 0, output)
    assert_equal(read_text(root + "/later"), "ran", "runner continued after timeout")
    assert_nested_reaped(root)

fn sigterm(fixture)
    root = temp_path(fixture)
    prepare_nested(root, "test_wait.bb")
    write_text(root + "/test_z.bb", "write_text(\"later\", \"ran\")\n")
    # Wait for the worker's own marker before reading the runner's child list.
    script = "set -eu; \"$1\" test . --timeout-ms 6000 & runner=$!; child=; " +
        "cleanup() { kill -KILL \"$runner\" 2>/dev/null || :; " +
        "if test -n \"$child\"; then kill -KILL \"$child\" 2>/dev/null || :; fi; wait \"$runner\" 2>/dev/null || :; }; " +
        "trap cleanup EXIT; i=0; while ! test -s nested.pids; do kill -0 \"$runner\"; " +
        "i=$((i + 1)); test \"$i\" -lt 1200; sleep 0.01; done; " +
        "set -- $(cat \"/proc/$runner/task/$runner/children\"); test \"$#\" -eq 1; child=$1; " +
        "started=$(awk '{print $22}' /proc/$child/stat); " +
        "kill -TERM \"$runner\"; status=0; wait \"$runner\" || status=$?; " +
        "test \"$status\" -eq 143; if test -e /proc/$child/stat; then " +
        "test \"$(awk '{print $22}' /proc/$child/stat)\" != \"$started\"; fi; test ! -e later; trap - EXIT"
    result = run_process(["sh", "-c", script, "signal-regression", repo + "/build/bluebird"], root, 8000, 1048576)
    assert_true(not result["timed_out"], "signal regression timed out")
    assert_equal(result["exit_code"], 0, string(result["stderr"]))
    assert_nested_reaped(root)

fn sigchld(fixture)
    root = temp_path(fixture)
    write_text(root + "/test_a.bb", "print(\"done\")\n")
    result = run_process(["sh", "-c", "trap '' CHLD; exec \"$1\" test .", "signal-regression",
        repo + "/build/bluebird"], root, 4000, 1048576)
    assert_true(not result["timed_out"], "SIGCHLD regression timed out")
    assert_true(find(checked(result, 0, ""), "PASS test_a.bb") >= 0, "runner reaps child with inherited SIGCHLD ignore")

fn library_empty_selection_status(fixture)
    check_library(fixture, "empty", "Tests: 0 passed, 0 failed, 1 skipped\n", "test suite failed")

fn library_failure_status(fixture)
    check_library(fixture, "fail", "FAIL bad [TestError] expected failure\n" +
        "PASS good\n" +
        "Tests: 1 passed, 1 failed, 0 skipped\n", "test suite failed")

fn library_fixture_hooks(fixture)
    check_library(fixture, "fixtures", "setup unit first\n" +
        "body unit first true\n" +
        "teardown unit first true\n" +
        "PASS unit first\n" +
        "setup unit setup\n" +
        "FAIL unit setup [setup IOError] setup failed\n" +
        "setup unit both\n" +
        "body unit both true\n" +
        "teardown unit both true\n" +
        "FAIL unit both [test TestError] body failed\n" +
        "FAIL unit both [teardown IOError] cleanup failed\n" +
        "setup unit teardown\n" +
        "body unit teardown true\n" +
        "teardown unit teardown true\n" +
        "FAIL unit teardown [teardown IOError] cleanup failed\n" +
        "setup unit later\n" +
        "body unit later true\n" +
        "teardown unit later true\n" +
        "PASS unit later\n" +
        "Tests: 2 passed, 3 failed, 1 skipped\n" +
        "2 3 1\n", "")

fn library_reference_fixture_and_failure_status(fixture)
    check_library(fixture, "ref_fixture", "teardown 10\n" +
        "FAIL ref [test ValueError] body interrupted\n" +
        "Tests: 0 passed, 1 failed, 0 skipped\n", "test suite failed")

fn library_results(fixture)
    check_library(fixture, "cases", "PASS unit good\n" +
        "FAIL unit bad [TestError] broken assumption\n" +
        "FAIL unit bytes [TestError] different bytes at byte 0: expected 98, got 97\n" +
        "FAIL unit wrong error [TestError] expected IOError, got ValueError\n" +
        "FAIL unit no error [TestError] expected ValueError, got no error\n" +
        "FAIL unit exception [ValueError] bad input\n" +
        "FAIL unit escaped [TestError] A\\nB\\rC\\tD\\x1bE\\x00F\\\\G\n" +
        "Tests: 1 passed, 6 failed, 1 skipped\n" +
        "1 6 1\n" +
        "Tests: 0 passed, 0 failed, 8 skipped\n" +
        "0 0 8\n" +
        "PASS clean\n" +
        "Tests: 1 passed, 0 failed, 0 skipped\n", "")

run_fixtures_or_fail([test_case("environment", environment),
    test_case("binary helpers", binary_helpers),
    test_case("discovery", discovery),
    test_case("sigterm", sigterm),
    test_case("sigchld", sigchld),
    test_case("file timeout reaps nested subprocesses", nested_timeout),
    test_case("library empty selection status", library_empty_selection_status),
    test_case("library failure status", library_failure_status),
    test_case("library fixture hooks", library_fixture_hooks),
    test_case("library reference fixture and failure status", library_reference_fixture_and_failure_status),
    test_case("library results", library_results)], "", setup, teardown)
