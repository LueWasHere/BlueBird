# error: immutable
fn f { imut x = 1; return ref x }
r = f()
@r = 2
