import sys
N = int(sys.argv[1]) if len(sys.argv) > 1 else 768
xs = []
for i in range(N):
    xs.append((i * 7919 + 12345) % 100000)
i = 1
while i < N:
    key = xs[i]
    j = i
    while j > 0 and xs[j - 1] > key:
        xs[j] = xs[j - 1]
        j = j - 1
    xs[j] = key
    i = i + 1
total = 0
for v in xs:
    total = (total * 31 + v) % 1000000007
print(total)
