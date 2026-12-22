N = 300000
total = 0
for i in 0..N
    t = [i, i + 1, i + 2, i + 3]
    total = total + t[0] + t[3]
print(total)
