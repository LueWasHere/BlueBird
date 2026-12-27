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
| `assert_equal(actual, expected, message)` | Compare values using BlueBird equality. On failure the diagnostic includes expected and actual values. Operands must be comparable. For collections, compare the properties the case cares about. |
| `assert_close(actual, expected, tolerance, message)` | Compare floats with a nonnegative absolute tolerance. |
| `assert_bytes_equal(actual, expected, message)` | Compare two packed bytes values. |
| `expect_error(name, body)` | Pass only when the function throws the exact named error. A panic remains fatal. |
| `run_tests(cases, filter)` | Run matching cases in list order, print a status per case, and return passed, failed, and skipped counts. The filter is a case-sensitive substring. An empty filter runs every case. |
| `run_or_fail(cases, filter)` | Print the same report and exit with a test failure if any case fails or if the filter selects none. |

A catchable assertion failure or other thrown error is recorded on its
case. Control characters and backslashes in failure messages are escaped
to keep each failure on one line. The runner then continues. Panics terminate the process immediately.
Run `make test` for the BlueBird regression suite and C unit tests.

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

## Discover test files from the CLI

Run `bluebird test DIR` to discover regular `test_*.bb` files directly inside
a directory. Files run in filename order, each in a fresh BlueBird process.
A test file can call `run_or_fail` or `run_fixtures_or_fail` to turn its case
results into a process exit status.

- `--filter TEXT` selects filenames containing a case-sensitive substring.
  This is separate from filtering cases inside a file.
- `--timeout-ms N` sets the deadline per file. The default is 5,000 ms.
  The allowed range is 1 to 3,600,000 ms. On timeout, the runner stops the
  worker and reaps its subprocesses, including those in separate process
  groups, before continuing with the next file. If SIGINT or SIGTERM
  interrupts the runner, it stops and reaps the active worker before exiting
  with status 128 plus the signal number.
- `--no-native` forwards the interpreter's native-loading opt-out to every
  worker.

Discovery is nonrecursive and skips symbolic links. Workers inherit the
caller's working directory and standard streams. The command returns zero
only when at least one file runs and all selected files pass. Failed files,
timeouts, and empty selections return one. CLI and runner errors return two.

## Subprocesses and temporary directories

Run `make testenv` and copy `build/packages/testenv` beside your test file.
These helpers use a Linux native provider. Compiled images use the standard
`--module-root` lookup and native-loading policy.

| Function | Behavior |
|---|---|
| `temp_dir()` | Create a private directory under `/tmp` and return a resource that owns it. |
| `temp_path(directory)` | Return the path while the resource is open. |
| `close_temp(directory)` | Remove the owned tree without following symlinks and close the resource. Repeated closes succeed. Unreachable directories receive best-effort cleanup. |
| `run_process(args, cwd, timeout_ms, output_limit)` | Execute an argument list directly with inherited environment and closed input via `/dev/null`. Use an empty cwd to inherit the current directory. |

The process result contains packed `stdout` and `stderr`, integer
`exit_code`, and boolean `timed_out`. A nonzero child exit is a result.
Signal exits use 128 plus the signal number. A timeout stops and reaps the
child process group and returns exit code -1 with output captured so far.
A launch failure or exceeding the per-stream output limit throws
`TestEnvError`. Choose a deadline from 1 through 3,600,000 ms and an
output limit from 1 byte through 1 MiB. The helper does not interpret
shell syntax in arguments.

Put `temp_dir` in fixture setup and `close_temp` in teardown for repeatable
cleanup. The [conformance case](../../tests/testlib/environment.bb) shows
the API in use.


## Repository regression suite

Run `make test` for the full suite, or `make test-selfhosted` to run the
BlueBird files on their own. Set `SELFTEST_FILTER` to select test filenames.

| Area | BlueBird coverage |
|---|---|
| Language, examples, and diagnostics | Positive and reject corpora, original source checksums, current examples, integration and regression cases, diagnostic positions, and README Fibonacci bounds |
| Modules and standard library | Module imports and diagnostics, source-free loading, stdlib resolution, built-ins, binary data, and file I/O |
| Runtime | Frame and source size, allocation limits, large branches, and live-heap behavior after unwinding |
| Documentation | Runnable examples, SDK snippets, public stdlib signatures, and local links |
| Bytecode and CLI | Frozen compatibility, generated verifier and execution vectors, opcode and branch-label coverage, image metadata, source roundtrips, atomic output, and mapped and stripped diagnostics |
| Extended file I/O | Text and binary modes, sparse and virtual files, descriptor pressure, file size limits, garbage collection, and independent file opcode verification |
| Test infrastructure | Discovery, filtering, timeouts, signal handling, assertion output, fixtures, process capture, and temporary directory ownership |
| Native extensions | Relocated SDK, packed bytes ABI, resources and finalizers, linkage, dynamic loading, callbacks, and argument and error contracts |
| Networking | TCP and UDP loopback, descriptor pressure, hostname lookup, IPv6 scope, HTTP/1.1 parser and raw-wire client and server checks, and TLS trust and shutdown behavior |
| Seeded checks | Arithmetic oracle, direct and compiled execution, malformed source and truncated image headers |

To compare GCC and Clang, pass the absolute paths to their separate build
directories. The comparison covers diagnostics, serialized images, and both
runners across debug, release, and stripped variants.

```sh
BB_GCC_BUILD=/path/to/gcc/build BB_CLANG_BUILD=/path/to/clang/build make test-cross-compiler
```

The final regression ports live in `tests/selftest/test_cli.bb`,
`test_file_io.bb`, and `test_bootstrap.bb`. `test_vector_integrity.bb`
checks that malformed images are rejected before producing output.
`test_generated_images.bb` verifies the disassembler and both execution runners.

The seeded suite generates deterministic arithmetic and malformed inputs. Use
`BB_TEST_SEED` and `BB_TEST_CASES` to replay or extend that sequence. For
longer runs, set `SELFTEST_TIMEOUT_MS` when invoking make. Use
`SELFTEST_FILTER=seeded` to run the seeded test file on its own.

`write_binary_fixture(path, data)`, `read_binary_fixture(path, limit)`,
and `assert_binary_fixture(path, expected, limit)` use packed bytes and cap
fixture reads at 1 MiB. `list_files(directory, suffix)` in `testenv` returns
sorted regular filenames without following symlinks.
