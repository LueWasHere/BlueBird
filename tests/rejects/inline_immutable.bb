# error: expected writable reference
fn inc(p: ref int32) { @p = 1 }
imut x: int32 = 0
inc(ref x)
