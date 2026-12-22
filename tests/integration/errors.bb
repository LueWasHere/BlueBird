fn positive(x: int32) -> int32 | !ValueError
    guard x > 0 else
        throw ValueError("expected " + "positive")
    guard (x > 100) { panic ValueError("too large") }
    return x

fn nested(n)
    if n == 0 { return positive(0) }
    return n + nested(n - 1)

fn early {
    try { return 5 }
    catch e { return 0 }
}

try
    print(early(), positive(1))
    try { print("discard", nested(6)) }
    catch reason { throw "inner: " + reason }
catch reason
    print(reason)
print("resumed")
