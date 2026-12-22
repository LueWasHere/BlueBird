# out: 1 720 2432902008176640000
fn factorial(n: Uint8) -> Uint64
    if n <= 1 { return 1 }
    return n * factorial(n - 1)
print(factorial(0), factorial(6), factorial(20))
