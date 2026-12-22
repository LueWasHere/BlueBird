# out: 0 1 1 55
# out: 7540113804746346429 12200160415121876738
# Compute only through F(n), so F(94) is never needed for F(93).
fn fib(n: Uint8) -> Uint64
    guard n <= 93 else { panic ValueError("out of range") }
    if n == 0 { return 0 }
    prev: Uint64 = 0
    curr: Uint64 = 1
    for _ in 1..n
        prev, curr = curr, prev + curr
    return curr
print(fib(0), fib(1), fib(2), fib(10))
print(fib(92), fib(93))
