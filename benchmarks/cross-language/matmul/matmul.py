import sys
N = int(sys.argv[1]) if len(sys.argv) > 1 else 48
a = []
b = []
for i in range(N):
    for j in range(N):
        a.append((i * 3 + j * 5 + 1) % 17)
        b.append((i * 7 + j * 11 + 2) % 13)
c = []
for i in range(N):
    for j in range(N):
        s = 0
        for k in range(N):
            s += a[i * N + k] * b[k * N + j]
        c.append(s)
total = 0
for v in c:
    total = (total * 131 + v) % 1000000007
print(total)
