REPS = 20000
total = 0
for r in 0..REPS
    a = 0
    b = 1
    for i in 0..47
        a, b = b, a + b
    total = (total + a) % 1000000007
print(total)
