# Put the named error in the image's descriptor table.
fn checked(n: int32) -> int32 | !DemoError
    if n < 0 { throw DemoError("negative") }
    return n
