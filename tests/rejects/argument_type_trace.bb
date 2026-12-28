# error: type mismatch
fn f(n: int32) { return n }
fn g() { return f("a") }
print(g())
