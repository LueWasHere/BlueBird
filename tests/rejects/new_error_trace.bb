# error: uncaught throw: two (ValueError)
fn f() { throw ValueError("one") }
fn g()
    try { f() }
    catch err { throw ValueError("two") }
g()
