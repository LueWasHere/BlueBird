N = 500000
x = 12345
total = 0
i = 0
while i < N
    x = (x * 48271) % 2147483647
    total = (total + x) % 1000000007
    i = i + 1
print(total)
