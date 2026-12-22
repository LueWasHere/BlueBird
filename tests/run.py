from pathlib import Path
from subprocess import run
from tempfile import TemporaryDirectory


def check(path, output="", error=None):
    result = run(["build/bluebird", path], capture_output=True, text=True, timeout=3)
    if (result.returncode != int(error is not None) or result.stdout != output
            or (error is None and result.stderr)
            or (error and error not in result.stderr)
            or "runtime error:" in result.stderr):
        raise AssertionError((path, result))


check("bluebird/examples/01_indentsVbraces.bb", "indent\nbraces\n")
check("bluebird/examples/02_autoSemicolons.bb", "one\ntwo\nthree\n")
check("bluebird/examples/03_none_reinforcement.bb", "pong\n")
check("bluebird/examples/04_scoping.bb", "inner 10\nouter 0\n")
check("tests/integration/functions.bb", "55\n8\n7\ntrue\nfalse\ntrue\ntrue\n")
check("benchmarks/fib.bb", "2971215073\n")
check("bluebird/examples/00_minimal.bb", "ok\n")
check("bluebird/examples/05_refVcopy.bb", "A\nB\nY\nZ\n")
check("bluebird/examples/06_mutVimut.bb", error="immutable")
check("tests/integration/mixed.bb", "1\n4\n9\n1\n2\n9\n")
check("tests/regression/typed_alias.bb", error="out of range")

with TemporaryDirectory() as directory:
    file = Path(directory) / "test.bb"
    file.write_text('x = 1; x = "hello"; print(x); x = true; print(x)')
    check(file, "hello\ntrue\n")
    file.write_text("fn step(n) { x = n; r = ref x; @r = x + 1; return x }\n"
                    "for i in 0..9000 { step(i) }\nprint(step(4), step(0))")
    check(file, "5 1\n")
    for source, message in [
        ("fn f { f() }\nf()", "call stack overflow"),
        ("fn f(x) {}\nf()", "too few arguments"),
        ("fn f() {}\nf(1)", "too many arguments"),
        ("fn f(x: Uint8) {}\nf(256)", "out of range"),
        ("fn f -> none { return 1 }", "signature"),
        ("fn f -> bool { return 1 }\nf()", "type mismatch"),
        ("fn f -> int32 {}\nf()", "missing return"),
        ("fn f {}\nprint(f())", "missing return"),
        ("fn f { if true { x = 1 }; print(x) }", "undefined variable"),
        ("return 2", "outside function"),
        ("f()\nfn f {}", "undefined function"),
        ("if 1 { print(1) }", "type mismatch"),
        ("fn f { if true\n    print(1)", "unexpected token"),
        ("print(1 == true)", "comparison type mismatch"),
        ('x: int32 = 1; x = "text"', "type mismatch"),
        ("imut x = 1; r = ref x; @r = 2", "immutable"),
        ("x = 1; r = ref x; x = ref r", "cycle"),
        ("x = 0; for i in 0..1 { x = ref i }", "escapes"),
        ("for i in 0..1 { print(i) }\nprint(i)", "undefined"),
        ("for i in 0..1 { print(i)", "unexpected token"),
        ("for i in 0..1\n  print(i)\n}", "unexpected token"),
        ("for i in 0..1\nprint(i)", "indented"),
        ("print(9223372036854775807 + 1)", "overflow"),
        ("print('oops)", "unterminated"),
        ("print(x)", "undefined"),
    ]:
        file.write_text(source)
        check(file, error=message)
print("BlueBird CLI tests passed")
