# out: [8, 2] [8, 2]
a = [1, 2]
r = ref a
fn show() { print(a, r) }
@r[0] = 8
show()
