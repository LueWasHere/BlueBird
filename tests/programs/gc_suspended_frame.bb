# out: [root, [0, 1, 2, 3]]
fn inner()
    for i in 0..3000 { junk = {"tmp": [i, "discard"]} }
    return 3
fn outer()
    xs = [0, 1, 2]
    append(xs, inner())
    return xs
print(["ro" + "ot", outer()])
