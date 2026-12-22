# out: 1 2 fizz buzz fizzbuzz
fn label(n)
    if n % 15 == 0 { return "fizzbuzz" }
    elif n % 3 == 0 { return "fizz" }
    elif n % 5 == 0 { return "buzz" }
    return string(n)
print(label(1), label(2), label(3), label(5), label(15))
