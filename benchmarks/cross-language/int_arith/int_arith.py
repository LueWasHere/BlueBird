import sys
N = int(sys.argv[1]) if len(sys.argv) > 1 else 500000
x = 12345
total = 0
for _ in range(N):
    x = (x * 48271) % 2147483647
    total = (total + x) % 1000000007
print(total)
