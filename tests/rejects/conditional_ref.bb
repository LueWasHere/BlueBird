# error: expected reference
fn make()
    x = 1
    return ref x
a = make() if true else 0
@a = 2
print(a)
