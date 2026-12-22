# out: 20
# out: [1, 2, 3, 20] 30
fn make(n)
    local: int32 = n
    return ref local
counter = make(10)
@counter = 20
items = [1, 2, 3]
append(items, counter)
print(counter)
@counter = 30
print(items, counter)
