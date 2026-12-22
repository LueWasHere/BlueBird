# error: expected reference
a = [1]
r = ref a
fn replace() { global r = [2] }
replace()
@r[0] = 8
print(a, r)
