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

pub fn sign(value) -> int64
    if value < 0 { return -1 }
    return 1 if value > 0 else 0

pub fn lcm(x: int64, y: int64) -> int64
    if x == 0 or y == 0 { return 0 }
    if x == -9223372036854775808 or y == -9223372036854775808
        throw ValueError("lcm exceeds int64")
    a = -x if x < 0 else x
    b = -y if y < 0 else y
    reduced = a / gcd(a, b)
    if reduced > 9223372036854775807 / b { throw ValueError("lcm exceeds int64") }
    return reduced * b
