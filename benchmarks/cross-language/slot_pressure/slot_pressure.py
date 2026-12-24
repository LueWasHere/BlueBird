import sys
N = int(sys.argv[1]) if len(sys.argv) > 1 else 100000
def mix(seed, n):
    a = seed
    b = seed + 1
    c = seed + 2
    d = seed + 3
    e = seed + 4
    f = seed + 5
    g = seed + 6
    h = seed + 7
    for _ in range(n):
        a = (a * 3 + b) % 1000003
        b = (b * 5 + c) % 1000003
        c = (c * 7 + d) % 1000003
        d = (d * 11 + e) % 1000003
        e = (e * 13 + f) % 1000003
        f = (f * 17 + g) % 1000003
        g = (g * 19 + h) % 1000003
        h = (h * 23 + a) % 1000003
    return (a + b + c + d + e + f + g + h) % 1000000007
print(mix(12345, N))
