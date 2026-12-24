from std.string import find

pub fn assert_true(condition: bool, message: string) -> none
    if not condition { throw TestError(message) }

pub fn assert_equal(actual, expected, message: string) -> none
    if actual != expected { throw TestError(message) }

pub fn assert_bytes_equal(actual: bytes, expected: bytes, message: string) -> none
    assert_equal(actual, expected, message)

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

pub fn run_tests(cases: list, filter: string) -> dict
    passed = 0
    failed = 0
    skipped = 0
    for entry in cases
        name: string = entry[0]
        body: callable = entry[1]
        if len(filter) > 0 and find(name, filter) < 0
            skipped = skipped + 1
            continue
        try
            body()
            passed = passed + 1
            print("PASS", name)
        catch error: Error
            failed = failed + 1
            print("FAIL", name, "[" + error.type + "]", report_message(error.message))
    print(f"Tests: {passed} passed, {failed} failed, {skipped} skipped")
    return {"passed": passed, "failed": failed, "skipped": skipped}

pub fn run_or_fail(cases: list, filter: string) -> none
    result = run_tests(cases, filter)
    if result["failed"] > 0 or result["passed"] == 0
        panic TestError("test suite failed")
