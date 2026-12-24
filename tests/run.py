from hashlib import sha256
import re
import sys
from pathlib import Path
from subprocess import run
from tempfile import TemporaryDirectory


counts = {"output": 0, "diagnostic": 0, "known": 0}


def check_diagnostic(path, stderr, message, location):
    # Match the message only on the header. Comments in negative fixtures
    # often contain the expected text and must never count as a diagnostic.
    lines = stderr.splitlines(keepends=True)
    if any(not re.fullmatch(r"  at .+ \(.*pc [0-9]+\)\n", line) for line in lines[3:]):
        return False
    stderr = "".join(lines[:3])
    if stderr.count("\n") != 3:
        return False
    header, excerpt, caret, trailing = stderr.split("\n")
    match = re.fullmatch(re.escape(str(path)) + r":([1-9]\d*):([1-9]\d*): error: (.+)", header)
    if not match or message not in match[3] or trailing:
        return False
    line, column = int(match[1]), int(match[2])
    if location and location != (line, column):
        return False
    source = Path(path).read_text().split("\n")[line - 1].replace("\t", "    ")
    return excerpt == f"{line:5} | {source}" and caret == "      | " + " " * (column - 1) + "^"


def check(path, output="", error=None, known=None, label=None, location=None):
    result = run(["build/bluebird", path], capture_output=True, text=True, timeout=3)
    if known and (result.returncode, result.stdout, result.stderr) == (1, "", known + "\n"):
        counts["known"] += 1
        print(f"KNOWN {label or path}: {known}")
        return
    if error is None:
        diagnostic = not result.stderr
    else:
        diagnostic = check_diagnostic(path, result.stderr, error, location)
    if result.returncode != int(error is not None) or result.stdout != output or not diagnostic:
        raise AssertionError(f"{label or path}: expected stdout={output!r}, error={error!r}, got {result}")
    if known:
        raise AssertionError(f"{label}: now passes, remove its known failure entry")
    counts["diagnostic" if error else "output"] += 1


def check_originals():
    root = Path("tests/original")
    manifest = dict(line.split("  ")[::-1] for line in (root / "SHA256SUMS").read_text().splitlines())
    if set(manifest) != {p.name for p in root.glob("*.bb")}:
        raise AssertionError("Original example set changed")
    for name, digest in manifest.items():
        if sha256((root / name).read_bytes()).hexdigest() != digest:
            raise AssertionError(f"{name} differs from the original snapshot")
    check(root / "00_minimal.bb", "ok\n")
    check(root / "01_indentsVbraces.bb", "indent\nbraces\n")
    check(root / "02_autoSemicolons.bb", "one\ntwo\nthree\n")
    check(root / "03_none_reinforcement.bb", "pong\n")
    check(root / "04_scoping.bb", "inner 10\nouter 0\n")
    check(root / "05_refVcopy.bb", "A\nB\nY\nZ\n")
    check(root / "06_mutVimut.bb", error="immutable binding")
    check(root / "09_datatypes.bb")
    # These spellings were deliberately retired. Pin the first diagnostic.
    for name, (message, location) in {
        "07_class_staticVinstance.bb": ("unexpected character", (2, 8)),
        "08_inheritance_override.bb": ("unexpected character", (2, 8)),
        "10_fib.bb": ("expected error type", (1, 39)),
        "99_testAll.bb": ("unexpected character", (18, 8)),
    }.items():
        check(root / name, error=message, location=location)


def check_examples():
    root = Path("bluebird/examples")
    cases = {
        "00_minimal.bb": ("ok\n",),
        "01_indentsVbraces.bb": ("indent\nbraces\n",),
        "02_autoSemicolons.bb": ("one\ntwo\nthree\n",),
        "03_none_reinforcement.bb": ("pong\n",),
        "04_scoping.bb": ("inner 10\nouter 0\n",),
        "05_refVcopy.bb": ("A\nB\nY\nZ\n",),
        "06_mutVimut.bb": ("", "immutable binding"),
        "07_class_staticVinstance.bb": ("static-like\nn=5\n", "instance required"),
        "08_inheritance_override.bb": ("base\nbase\n…and sub\n",),
        "09_datatypes.bb": ("",),
        "10_fib.bb": ("55\n7540113804746346429\n7540113804746346429\n",),
        "99_testAll.bb": ("...\nFoo\nBar!\nBar!\nz\ny\nz\ntrue! What does mine say?\n",),
    }
    if set(cases) != {p.name for p in root.glob("*.bb")}:
        raise AssertionError("Update the current example expectations")
    for name, expected in cases.items():
        check(root / name, *expected)

    # Probe values without requiring the original declarations to print them.
    with TemporaryDirectory() as directory:
        program = Path(directory) / "probe.bb"
        program.write_text((root / "09_datatypes.bb").read_text() +
                           "\nprint(Uint32, Ufloat32, some_char, t_string, some_bool, bool)\n")
        check(program, "2147483647 1.00002 A asdasdasd false true\n")
        program.write_text((root / "10_fib.bb").read_text() +
                           "\nfor n in 0..94 { print(fib_naive(n), fib_idiomatic(n)) }\n"
                           "for n in 0..13 { print(fib_rec(n)) }\n")
        fib = [0, 1]
        while len(fib) < 94:
            fib.append(fib[-1] + fib[-2])
        check(program, cases["10_fib.bb"][0] + "".join(f"{x} {x}\n" for x in fib)
              + "".join(f"{x}\n" for x in fib[:13]))
        all_source = (root / "99_testAll.bb").read_text()
        program.write_text(all_source + '\ndoggy.speak()\ndoggy.speak_name()\n'
                           'print(PrivatesAndPublics().pubValue)\n')
        check(program, cases["99_testAll.bb"][0] + "Woof!\nDog\nsome value\n")
        # Run each deliberately invalid usage in isolation so one cannot hide the rest.
        for statement, diagnostic in [
            ("Dog.speak_name()", "instance required"),
            ("Dog()", "wrong argument count"),
            ("whine(true)", "type mismatch"),
            ('cantTouchMe = ""', "immutable binding"),
        ]:
            program.write_text(all_source + "\n" + statement + "\n")
            check(program, "" if "immutable" in diagnostic else cases["99_testAll.bb"][0],
                  error=diagnostic, label=statement)



def check_locations():
    # Exercise the lexer, parser, resolver, code generator and VM independently.
    cases = [
        ('x = 1\r\n\tprint("ok", $)\r\n', "unexpected character", (2, 17)),
        ('print("oops)', "unterminated string", (1, 7)),
        ('\n   ### open\n', "unterminated block comment", (2, 4)),
        ('print(1 + 2\n', "expected ')'", (1, 12)),
        ('for i in 0..1 {\n    print(i)', "expected '}'", (2, 13)),
        ('print(f"abc {missing}")', "undefined variable", (1, 14)),
        ('print("🐦", unknown)', "undefined variable", (1, 13)),
        ('x: Bogus = 1', "unknown type", (1, 4)),
        ('fn f(n) {\n    return 10 / n\n}\nf(0)', "division by zero", (2, 15)),
        ('x = 2; panic ValueError("stop")', "panic: stop", (1, 8)),
        ('try {\n    throw InputError("no")\n} catch e: OtherError {}', "uncaught throw", (2, 5)),
    ]
    with TemporaryDirectory() as directory:
        path = Path(directory) / "bad example.bb"
        for source, message, location in cases:
            path.write_bytes(source.encode())
            check(path, error=message, location=location)


check_locations()
check_originals()
check_examples()
check("tests/integration/classes.bb", "animal\nMax: woof\n1 0 dog\nMax: woof\n2 Max\nMax: woof\n2\n")
check("tests/integration/typed_errors.bb", "InputError bad input\nValueError value\nError text\ngone\nlocal\n")
check("tests/regression/object_roots.bb", "alive!\n")
check("tests/integration/strings.bb", 'BlueBird: {x} = 8\none\ntwo it\'s a"b \\\n[4, 5]\n')
check("tests/regression/escaping.bb", "11 8 10\nalive\n")
check("tests/integration/collections.bb",
      "[4, 5, 3] [1, 2]\nfirst 11\nsecond 20\n2\n2 4\n2 3\ndone\n")
check("tests/integration/numbers.bb",
      "-128 32767 65535 18446744073709551615\n-9223372036854775808 42 3 false\n"
      "0.375 -200 18446744073709551615\n")
check("tests/integration/operators.bb",
      "14 20 -2 -1 2\ntrue true\nfalse true\nbluebird 8\n[1, [2, three], true] three 3 0\n")
check("tests/integration/errors.bb", "5 1\ninner: expected positive\nresumed\n")
check("tests/regression/heap_roots.bb", "live! 2 operand! 3 frame\ncaught\n")
check("tests/integration/functions.bb", "55\n8\n7\ntrue\nfalse\ntrue\ntrue\n")
check("benchmarks/fib.bb", "2971215073\n")
check("tests/integration/mixed.bb", "1\n4\n9\n1\n2\n9\n")
check("tests/regression/typed_alias.bb", error="out of range")

for path in sorted(Path("tests/rejects").glob("*.bb")):
    header = path.read_text().splitlines()[0]
    if not header.startswith("# error: ") or not header[9:]:
        raise ValueError(f"{path}: missing expected diagnostic")
    check(path, error=header[9:])

for path in sorted(Path("tests/programs").glob("*.bb")):
    lines = path.read_text().splitlines()
    expected = [line[7:] for line in lines if line.startswith("# out: ")]
    if not expected:
        raise ValueError(f"{path}: missing expected output")
    check(path, "".join(line + "\n" for line in expected))


# Keep the documented functions byte-for-byte intact. Inject a single
# invocation per process so a panic cannot hide later boundary checks.
def check_readme():
    readme = Path("README.md").read_bytes()
    cases = {0: 0, 1: 1, 2: 1, 10: 55, 47: 2971215073,
             92: 7540113804746346429, 93: 12200160415121876738, 94: None}
    with TemporaryDirectory() as directory:
        for name in ("fib_naive", "fib_idiomatic"):
            fixture = Path("tests/readme") / (name + ".bb")
            source = fixture.read_bytes()
            example = source + f"\nprint({name}(10))\n".encode()
            if b"```bluebird\n" + example + b"```" not in readme:
                raise AssertionError(f"{fixture} differs from the README")
            for n, expected in cases.items():
                label = f"{name}({n})"
                path = Path(directory) / f"{name}_{n}.bb"
                path.write_bytes(source + f"\nprint({label})\n".encode())
                if expected is None:
                    check(path, error="panic:", label=label)
                else:
                    check(path, f"{expected}\n", label=label)


check_readme()
print(f"BlueBird: {counts['output']} output checks, {counts['diagnostic']} expected errors, "
      f"{counts['known']} known failures")
if "--strict" in sys.argv and counts["known"]:
    raise SystemExit(1)
