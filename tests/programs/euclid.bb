# out: 6 1 13
fn gcd(a, b) {
    while b != 0
        a, b = b, a % b
    return a
}
print(gcd(48, 18), gcd(17, 11), gcd(13, 0))
