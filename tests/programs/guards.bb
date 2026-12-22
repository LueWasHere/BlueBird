# out: negative zero positive
fn sign(n) {
    guard n >= 0 else { return "negative" }
    guard (n == 0) { return "zero" }
    return "positive"
}
print(sign(-1), sign(0), sign(1))
