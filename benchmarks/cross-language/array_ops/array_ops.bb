ROUNDS = 800
n = 512
base = []
for i in 0..n
    append(base, (i * 7919 + 12345) % 100003)
filtered = []
for i in 0..n
    v = base[i]
    if v % 2 == 1 { append(filtered, v) }
rev = []
for i in 0..n
    append(rev, base[n - 1 - i])
total = 0
for r in 0..ROUNDS
    s = 0
    for v in filtered
        s = s + v
    for v in rev
        s = s + v
    total = (total + s) % 1000000007
print(total)
