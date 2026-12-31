# error: expected writable reference
x: int32 = 1
imut q = ref x
fn inc(p: ref int32) { @p = 2 }
fn run() { inc(q) }
run()
