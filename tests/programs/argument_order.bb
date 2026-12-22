# out: 1 2 2
x = 1
fn next()
    global x = 2
    return x
print(x, next(), x)
