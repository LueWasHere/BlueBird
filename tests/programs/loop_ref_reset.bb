# out: 1
# out: 2
# out: 3
# out: 4
fn f(n)
    a = n
    return ref a
for i in 0..4
    r = f(i)
    @r = i+1
    print(r)
