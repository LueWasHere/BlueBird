# out: 9 9 9
# out: 9
x = 1
a = ref x
b = ref a
fn read() { print(a) }
@b = 9
print(x, a, b)
read()
