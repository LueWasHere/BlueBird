from testenv import run_process
from testlib import assert_equal
from testlib import assert_true
from std.string import find
from std.string import split
from std.string import starts_with

pub fn invoke(args: list, code: int32) -> dict
    result = run_process(args, "", 10000, 1048576)
    assert_true(not result["timed_out"], "process timed out: " + string(args))
    stderr = string(result["stderr"])
    assert_true(find(stderr, "Sanitizer") < 0 and find(stderr, "runtime error:") < 0, stderr)
    assert_equal(result["exit_code"], code, "unexpected status for " + string(args) + ": " + stderr)
    return result

pub fn expect_output(args: list, output: string) -> none
    result = invoke(args, 0)
    assert_equal(result["stdout"], bytes(output), "unexpected stdout for " + string(args))
    assert_equal(len(result["stderr"]), 0, "unexpected stderr for " + string(args))

pub fn expect_diagnostic(args: list, message: string) -> none
    result = invoke(args, 1)
    assert_true(find(string(result["stderr"]), message) >= 0, "missing diagnostic: " + message)

fn right(text, offset)
    result = ""
    for i in offset..len(text)
        result = result + text[i]
    return result

fn repeated(space_count)
    result = ""
    for i in 0..space_count
        result = result + " "
    return result

pub fn diagnostic_position(path, stderr, expected, location)
    lines = split(stderr, "\n")
    assert_true(len(lines) >= 4, "missing diagnostic lines: " + path)
    marker = path + ":"
    assert_true(starts_with(lines[0], marker), "wrong diagnostic source: " + path)
    parts = split(right(lines[0], len(marker)), ":")
    assert_true(len(parts) >= 4 and parts[2] == " error", "missing error header: " + path)
    line = int64(parts[0])
    col = int64(parts[1])
    assert_true(line > 0 and col > 0 and find(right(lines[0], len(marker + parts[0] + ":" + parts[1] + ": error: ")), expected) >= 0,
                "wrong diagnostic message: " + path)
    if len(location) > 0
        assert_equal(line, location[0], "wrong diagnostic line: " + path)
        assert_equal(col, location[1], "wrong diagnostic column: " + path)
    source = split(read_text(path), "\n")
    raw = source[line - 1]
    if len(raw) > 0 and raw[len(raw) - 1] == "\r"
        raw = split(raw, "\r")[0]
    excerpt = join(split(raw, "\t"), "    ")
    number = string(line)
    assert_equal(lines[1], repeated(5 - len(number)) + number + " | " + excerpt, "wrong source excerpt: " + path)
    assert_equal(lines[2], "      | " + repeated(col - 1) + "^", "wrong caret placement: " + path)
    assert_equal(lines[len(lines) - 1], "", "diagnostic needs a trailing newline: " + path)
    for i in 3..len(lines) - 1
        if starts_with(lines[i], "  ... ") and find(lines[i], " frames omitted ...") >= 0 { continue }
        assert_true(starts_with(lines[i], "  at ") and find(lines[i], "pc ") >= 0, "invalid stack frame: " + path)

