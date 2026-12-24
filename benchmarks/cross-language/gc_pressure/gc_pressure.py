import sys
N = int(sys.argv[1]) if len(sys.argv) > 1 else 300000
total = 0
for i in range(N):
    t = [i, i + 1, i + 2, i + 3]
    total = total + t[0] + t[3]
print(total)
