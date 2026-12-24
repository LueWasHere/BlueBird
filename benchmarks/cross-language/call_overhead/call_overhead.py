import sys
N = int(sys.argv[1]) if len(sys.argv) > 1 else 500000
def add(a, b):
    return a + b
total = 0
for i in range(N):
    total = add(total, i % 13)
print(total)
