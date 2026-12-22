# out: 500500
fn sum(n) -> int64
    if n == 0 { return 0 }
    return n + sum(n - 1)
print(sum(1000))
