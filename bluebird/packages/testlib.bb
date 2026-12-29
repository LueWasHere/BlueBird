from std.string import find

pub fn assert_true(condition: bool, message: string) -> none
    if not condition { throw TestError(message) }

pub fn assert_equal(actual, expected, message: string) -> none
    if actual != expected
        throw TestError(message + ": expected " + string(expected) + ", got " + string(actual))

pub fn assert_bytes_equal(actual: bytes, expected: bytes, message: string) -> none
    if actual == expected { return }
    assert_equal(len(actual), len(expected), message + " length")
    for i in 0..len(actual)
        if actual[i] != expected[i]
            assert_equal(actual[i], expected[i], message + " at byte " + string(i))

pub fn assert_close(actual: float64, expected: float64, tolerance: float64, message: string) -> none
    if tolerance < 0.0 { throw TestError(message + ": negative tolerance") }
    if actual - expected > tolerance or expected - actual > tolerance
        throw TestError(message + ": expected " + string(expected) + ", got " + string(actual) +
            ", tolerance " + string(tolerance))

pub fn expect_error(name: string, body: callable) -> none
    try
        body()
    catch error: Error
        if error.type == name { return }
        throw TestError("expected " + name + ", got " + error.type)
    throw TestError("expected " + name + ", got no error")

pub fn test_case(name: string, body: callable) -> list
    if len(name) == 0 { throw TestError("test name must not be empty") }
    for c in bytes(name)
        if c < 32 or c == 127 { throw TestError("invalid control character in test name") }
    return [name, body]

fn report_message(message)
    # Escape control bytes and backslashes so one failure occupies one line.
    digits = bytes("0123456789abcdef")
    result = []
    for octet in bytes(message)
        if octet == 10 or octet == 13 or octet == 9 or octet == 92
            append(result, 92)
            escaped = octet
            if octet == 10 { escaped = 110 }
            if octet == 13 { escaped = 114 }
            if octet == 9 { escaped = 116 }
            append(result, escaped)
        else
            if octet < 32 or octet == 127
                append(result, 92)
                append(result, 120)
                append(result, digits[octet / 16])
                append(result, digits[octet % 16])
            else
                append(result, octet)
    return string(bytes(result))

fn case_failures(name, body, hooks)
    failures = []
    if len(hooks) == 0
        try
            body()
        catch error: Error
            append(failures, ["", error])
        return failures
    setup: callable = hooks[0]
    teardown: callable = hooks[1]
    fixture = []
    try
        fixture = setup(name)
    catch error: Error
        append(failures, ["setup ", error])
        return failures
    try
        body(fixture)
    catch error: Error
        append(failures, ["test ", error])
    try
        teardown(fixture)
    catch error: Error
        append(failures, ["teardown ", error])
    return failures

fn run(cases, filter, hooks)
    passed = 0
    failed = 0
    skipped = 0
    for entry in cases
        name: string = entry[0]
        body: callable = entry[1]
        if len(filter) > 0 and find(name, filter) < 0
            skipped = skipped + 1
            continue
        failures = case_failures(name, body, hooks)
        if len(failures) == 0
            passed = passed + 1
            print("PASS", name)
        else
            failed = failed + 1
            for failure in failures
                error = failure[1]
                print("FAIL", name, "[" + failure[0] + error.type + "]", report_message(error.message))
    print(f"Tests: {passed} passed, {failed} failed, {skipped} skipped")
    return {"passed": passed, "failed": failed, "skipped": skipped}

pub fn run_tests(cases: list, filter: string) -> dict
    return run(cases, filter, [])

pub fn run_fixture_tests(cases: list, filter: string, setup: callable, teardown: callable) -> dict
    return run(cases, filter, [setup, teardown])

fn require_success(result)
    if result["failed"] > 0 or result["passed"] == 0
        panic TestError("test suite failed")

pub fn run_or_fail(cases: list, filter: string) -> none
    require_success(run_tests(cases, filter))

pub fn run_fixtures_or_fail(cases: list, filter: string, setup: callable, teardown: callable) -> none
    require_success(run_fixture_tests(cases, filter, setup, teardown))

pub fn write_binary_fixture(path: string, data: bytes) -> none
    f = open(path, "wb")
    try
        assert_equal(f.write(data), len(data), "short binary fixture write")
    catch error: Error
        f.close()
        throw error
    f.close()

pub fn read_binary_fixture(path: string, limit: int32) -> bytes
    if limit < 0 or limit > 1048576 { throw TestError("invalid binary fixture limit") }
    f = open(path, "rb")
    data: bytes = bytes([])
    try
        if f.seek(0, 2) > limit { throw TestError("binary fixture exceeds its limit") }
        f.seek(0)
        data = f.read_bytes(limit)
        if len(f.read_bytes(1)) > 0 { throw TestError("binary fixture exceeds its limit") }
    catch error: Error
        f.close()
        throw error
    f.close()
    return data

pub fn assert_binary_fixture(path: string, expected: bytes, limit: int32) -> none
    assert_bytes_equal(read_binary_fixture(path, limit), expected, "binary fixture differs: " + path)
