fn fib_idiomatic(nth: Uint8) -> Uint64 | !ValueError
    guard nth <= 93 else
        panic ValueError("nth > 93 overflows Uint64")

    mut a: Uint64 = 0
    mut b: Uint64 = 1

    for _ in 0..nth
        a, b = b, a + b

    return a
