import sys
N = int(sys.argv[1]) if len(sys.argv) > 1 else 4000
best = 0
for start in range(1, N):
    x = start
    steps = 0
    while x != 1:
        if x % 2 == 0:
            x = x // 2
        else:
            x = 3 * x + 1
        steps = steps + 1
    if steps > best:
        best = steps
print(best)
