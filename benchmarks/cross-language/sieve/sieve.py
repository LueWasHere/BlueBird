import sys
N = int(sys.argv[1]) if len(sys.argv) > 1 else 5000
flags = []
for _ in range(N + 1):
    flags.append(1)
i = 2
while i * i <= N:
    if flags[i] == 1:
        j = i * i
        while j <= N:
            flags[j] = 0
            j = j + i
    i = i + 1
count = 0
for i in range(2, N + 1):
    if flags[i] == 1:
        count += 1
print(count)
