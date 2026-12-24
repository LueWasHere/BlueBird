pub fn min(a, b)
    return a if a < b else b

pub fn max(a, b)
    return a if a > b else b

pub fn clamp(value, low, high)
    if low > high { throw ValueError("invalid clamp bounds") }
    return min(high, max(low, value))

pub fn gcd(a: int64, b: int64) -> int64
    while b != 0
        if b == -1 { return 1 }
        remainder = a % b
        a = b
        b = remainder
    if a == -9223372036854775808 { throw ValueError("gcd exceeds int64") }
    return -a if a < 0 else a
