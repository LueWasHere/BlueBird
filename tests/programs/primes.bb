# out: [2, 3, 5, 7, 11, 13, 17, 19]
primes = []
for n in 2..20
    prime = true
    for d in 2..n
        if n % d == 0 { prime = false; break }
    if prime { append(primes, n) }
print(primes)
