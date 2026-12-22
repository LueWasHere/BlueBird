# error: out of range
fn f { x: int8 = 1; return ref x }
r = f()
@r = 256
