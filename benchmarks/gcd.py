def gcd(a, b):
    while b != 0:
        a, b = b, a % b
    return a


total = 0
for n in range(1, 10001):
    total += gcd(n, 12345)
print(total)
