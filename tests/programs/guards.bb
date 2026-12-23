# out: negative zero positive
fn sign(n) {
    guard n >= 0 else { return "negative" }
    guard (n == 0) { return "zero" }
    return "positive"
}
print(sign(-1), sign(0), sign(1))

# out: plain
# out: parenthesized
# out: braced
# out: both
# out: continued 1
# out: else plain
# out: else parenthesized
# out: else braced
# out: else both
# out: continued 0
fn styles(n) {
    guard n > 0
        print("plain")
    guard (n > 0)
        print("parenthesized")
    guard n > 0 { print("braced") }
    guard (n > 0) { print("both") }
    guard n > 0 else
        print("else plain")
    guard (n > 0) else
        print("else parenthesized")
    guard n > 0 else { print("else braced") }
    guard (n > 0) else { print("else both") }
    print("continued", n)
}
styles(1)
styles(0)
