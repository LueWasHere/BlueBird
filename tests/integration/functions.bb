fn fib(n: Uint8) -> Uint64
    if (n == 0) { return 0 }
    elif n == 1
        return 1
    else { return fib(n - 1) + fib(n - 2) }

fn diff(a: int32, b: int32) -> int32 {
    if a < b
        return b - a
    return a - b
}

fn sum(n) {
    total = 0
    for i in 0..n
        total = total + i
    return total
}

print(fib(10))
print(diff(2, sum(5)))
print(diff(12, 5))
print((1 + 2) >= 3)
print(3 > 4)
print(3 <= 3)
print("one" != "two")
