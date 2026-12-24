import sys
N = int(sys.argv[1]) if len(sys.argv) > 1 else 600
total = 0
for i in range(N):
    for j in range(N):
        total = total + (i * j) % 7
print(total)
