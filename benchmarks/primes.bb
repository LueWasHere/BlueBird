fn prime(n)
    d = 2
    while d * d <= n
        if n % d == 0 { return false }
        d = d + 1
    return true

count = 0
for n in 2..10001
    if prime(n) { count = count + 1 }
print(count)
