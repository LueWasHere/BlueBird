# error: uncaught throw: oops 42 (ValueError)
class Box
    fn leaf(n) { throw ValueError(f"oops {n}") }
fn capture()
    try { Box.leaf(42) }
    catch e { return e }
fn raise_again(e) { throw e }
saved = capture()
raise_again(saved)
