import sys
ROUNDS = int(sys.argv[1]) if len(sys.argv) > 1 else 800
n = 512
base = []
for i in range(n):
    base.append((i * 7919 + 12345) % 100003)
filtered = []
for i in range(n):
    v = base[i]
    if v % 2 == 1:
        filtered.append(v)
rev = []
for i in range(n):
    rev.append(base[n - 1 - i])
total = 0
for _ in range(ROUNDS):
    s = 0
    for v in filtered:
        s += v
    for v in rev:
        s += v
    total = (total + s) % 1000000007
print(total)
