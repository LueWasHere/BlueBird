# out: 4
# out: 4
fn make()
    x = 1
    return ref x
a = make()
fn read() { print(a) }
@a = 4
print(a)
read()
