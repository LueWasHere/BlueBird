# error: uncaught throw: failure 7 (ValueError)
fn leaf(n) { throw ValueError(f"failure {n}") }
fn capture(n)
    try { leaf(n) }
    catch err { return err }
a = capture(7)
b = capture(8)
throw a
