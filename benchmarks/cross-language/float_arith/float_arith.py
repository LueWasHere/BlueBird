import sys
N = int(sys.argv[1]) if len(sys.argv) > 1 else 200000
x = 1.0
total = 0.0
for i in range(N):
    x = (x * 1.000001 + 0.5) / 1.000001
    total += x / float(i + 1)
print(int(total * 1000.0))
