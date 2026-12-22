# out: 2 2
# out: 2
x = 1
a = ref x
fn read() { print(a) }
@a = 2
print(x, a)
read()
