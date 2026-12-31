# error: expected writable reference
x: list = [1]
imut q = ref x
fn inc(p: ref list) { @p[0] = 2 }
g = inc
g(q)
