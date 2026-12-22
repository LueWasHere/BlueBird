# out: 1 8 8
# out: 1 8 12
a = 1
b = 2
r = ref a
s = ref r
fn display() { print(a, b, r) }
fn replace() { global r = 12 }
r = ref b
@s = 8
display()
replace()
display()
