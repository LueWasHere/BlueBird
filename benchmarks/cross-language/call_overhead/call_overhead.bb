N = 500000
fn add(a, b)
    return a + b
total = 0
for i in 0..N
    total = add(total, i % 13)
print(total)
