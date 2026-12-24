import sys
REPS = int(sys.argv[1]) if len(sys.argv) > 1 else 20000
total = 0
for _ in range(REPS):
    a, b = 0, 1
    for _ in range(47):
        a, b = b, a + b
    total = (total + a) % 1000000007
print(total)
