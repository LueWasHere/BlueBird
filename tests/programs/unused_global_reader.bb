# out: 7
x = 1
a = ref x
fn unused() { print(a) }
x = 7
print(a)
