N = 48
a = []
b = []
for i in 0..N
    for j in 0..N
        append(a, (i * 3 + j * 5 + 1) % 17)
        append(b, (i * 7 + j * 11 + 2) % 13)
c = []
for i in 0..N
    for j in 0..N
        s = 0
        for k in 0..N
            s = s + a[i * N + k] * b[k * N + j]
        append(c, s)
total = 0
for v in c
    total = (total * 131 + v) % 1000000007
print(total)
