# out: 12492500 19991 50004998
fn immediate(x: int64, y: int64)
    if x < 5000 { y = x - 3 }
    return y
fn variable(x: int64, y: int64)
    if x < y { y = x - 3 }
    return y
fn base(x: int64)
    if x <= 1 { return x }
    return x + 1
a = 0
b = 0
c = 0
for i in 0..10000
    a = a + immediate(i,2)
    b = b + variable(i,2)
    c = c + base(i)
print(a,b,c)
