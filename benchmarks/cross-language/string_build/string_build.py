import sys
N = int(sys.argv[1]) if len(sys.argv) > 1 else 20000
s = ""
for _ in range(N):
    s = s + "12"
total = 0
for i in range(len(s)):
    total += int(s[i])
print(len(s), total)
