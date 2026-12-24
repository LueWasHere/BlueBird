# BlueBird test library

Run `make testlib` and copy `build/packages/testlib.bb` beside your test
program. The library is written in BlueBird and works with `--no-native`.

```text
from testlib import test_case
from testlib import assert_equal
from testlib import run_or_fail

fn checks_addition()
    assert_equal(2 + 3, 5, "sum")

run_or_fail([test_case("math addition", checks_addition)], "")
```

The example prints one passing case and a totals line.

| Function | Behavior |
|---|---|
| `test_case(name, body)` | Register a named zero-argument function as a case value. Pass the values in the desired execution order. |
| `assert_true(condition, message)` | Throw `TestError` when a boolean condition is false. |
| `assert_equal(actual, expected, message)` | Compare values using BlueBird equality. Operands must be comparable. For collections, compare the properties the case cares about. |
| `assert_bytes_equal(actual, expected, message)` | Compare two packed bytes values. |
| `expect_error(name, body)` | Pass only when the function throws the exact named error. A panic remains fatal. |
| `run_tests(cases, filter)` | Run matching cases in list order, print a status per case, and return passed, failed, and skipped counts. The filter is a case-sensitive substring. An empty filter runs every case. |
| `run_or_fail(cases, filter)` | Print the same report and exit with a test failure if any case fails or if the filter selects none. |

A catchable assertion failure or other thrown error is recorded on its
case. Control characters and backslashes in failure messages are escaped
to keep each failure on one line. The runner then continues. Panics terminate the process immediately.
Case discovery, timeouts, and Python harness migration are later milestones.

## Fixtures

Call `run_fixture_tests(cases, filter, setup, teardown)` to create a fresh
fixture for each selected case. `setup(name)` returns the fixture value.
The test body and `teardown(fixture)` each receive that value under the
normal BlueBird argument rules. Use a resource or return a reference from setup when the body and teardown
need to share mutable state. For a reference fixture, both callbacks must
declare a matching `ref` parameter to receive the cell. Ordinary parameters
read the value.

If setup throws, the body and teardown are skipped for that case. If the
test body throws after successful setup, teardown still runs. If both
throw, the report shows both failures and counts the case once. Cases
excluded by the filter run neither hook. Panics still stop execution.

Use `run_fixtures_or_fail(cases, filter, setup, teardown)` to turn the
report into the same CI exit behavior as `run_or_fail`.

The [conformance programs](../../tests/testlib/) exercise this library in
source mode, compiled mode, and standalone `bbvm`.
