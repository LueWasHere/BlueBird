# out: [1, 8] [1, 2]
fn make()
    items = [1, 2]
    return ref items
r = make()
snapshot = r
@r[1] = 8
print(r, snapshot)
