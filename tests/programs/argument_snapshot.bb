# out: 1 2 2 5
x = 1
fn inc()
    global x = x + 1
    return x
print(x, inc(), x, x + inc())
