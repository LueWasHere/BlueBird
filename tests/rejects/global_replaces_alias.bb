# error: expected reference
x = 2
a = ref x
fn replace() { global a = 5 }
replace()
@a = 8
print(x, a)
