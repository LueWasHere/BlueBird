# error: out of range
x: Uint8 = 1
r = ref x
fn read() { print(x, r) }
@r = 256
