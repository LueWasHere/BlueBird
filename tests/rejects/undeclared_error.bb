# error: undeclared error type
fn f -> none | !InputError { throw ValueError("bad") }
try { f() } catch e {}
