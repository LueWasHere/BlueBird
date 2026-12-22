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
check("bluebird/examples/07_class_staticVinstance.bb", "static-like\nn=5\n", "instance required")
check("bluebird/examples/08_inheritance_override.bb", "base\nbase\n…and sub\n")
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
        ('fn f -> none | !InputError { throw ValueError("bad") }\ntry { f() } catch e {}',
         "undeclared error type"),
        ('class A {}\nclass B { fn &init { if false { super(A) } } }\nB()', "base not initialized"),
        ("class C { priv x = 1 }\nprint(C().x)", "private field"),
        ("class C { priv x = 1 }\nc = C()\nc.x = 3", "private field"),
        ("class C { priv fn f {} }\nC.f()", "private method"),
        ("class C { priv fn &init {} }\nC()", "private constructor"),
        ("class C { fn &init(x) {} }\nC()", "wrong argument count"),
        ("class C { fn f(x) {} }\nC.f()", "wrong argument count"),
        ("class C { fn f {} }\nC.g()", "unknown method"),
        ("class C { fn &init { super(C) } }", "invalid base"),
        ("class C { x: Uint8 = 1 }\nc = C()\nc.x = 256", "out of range"),
        ("class C { imut x = 1 }\nc = C()\nc.x = 2", "immutable field"),
        ("class C { x = 1; fn f { this.x = 2 } }\nimut c = C()\nc.f()", "immutable instance"),
        ("class A {}\nclass B {}\nx: A = B()", "class type mismatch"),
        ('x: InputError = ValueError("bad")', "error type mismatch"),
        ('try { panic ValueError("fatal") } catch e: ValueError {}', "panic: fatal"),
        ('try { throw ValueError("bad") } catch e: OtherError {}', "uncaught throw: bad"),
        ("print(this.x)", "this outside method"),
        ("fn &init {}", "invalid function declaration"),
        ('print(f"{1")', "unterminated"),
        ('print(f"}")', "unmatched"),
        ('print("bad\\q")', "unknown escape"),
        ("fn f { imut x = 1; return ref x }\nr = f()\n@r = 2", "immutable"),
        ("fn f { x: int8 = 1; return ref x }\nr = f()\n@r = 256", "out of range"),
        ("break", "outside loop"),
        ("continue", "outside loop"),
        ("imut a = [1]; a[0] = 2", "immutable"),
        ('print({"x": 1, "x": 2})', "duplicate key"),
        ('print({}["x"])', "missing dictionary key"),
        ('while true { try { break } catch err {} }\nthrow "after"', "uncaught throw"),
        ("print(int8(128))", "out of range"),
        ("print(Uint16(-1))", "out of range"),
        ("print(Uint64(0) - 1)", "overflow"),
        ("print(18446744073709551615 + 1)", "overflow"),
        ("print(int64(1e50))", "out of range"),
        ("print(Ufloat32(-0.5))", "negative unsigned"),
        ("print(1.0 + 2)", "type mismatch"),
        ('try { panic "stop" } catch e { print(e) }', "panic: stop"),
        ('throw "lost"', "uncaught throw: lost"),
        ('try { print(1) }', "expected catch"),
        ('try { throw "x" } catch e {}\nprint(e)', "undefined variable"),
        ('fn f { try { return 1 } catch e {} }\nf()\nthrow "out"', "uncaught throw: out"),
        ("print(3 / 0)", "division by zero"),
        ("print(3 % 0)", "division by zero"),
        ("print(9223372036854775807 * 2)", "overflow"),
        ("print((-9223372036854775807 - 1) / -1)", "overflow"),
        ("print(-9223372036854775807 * -2)", "overflow"),
        ("print(true and 1)", "type mismatch"),
        ("print([1][-1])", "index out of range"),
        ("print([][0])", "index out of range"),
        ("print(len(2))", "expected list or string"),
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
