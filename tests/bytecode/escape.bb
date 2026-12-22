fn make(n)
    local: int32 = n
    return ref local

counter = make(10)
@counter = 20
items = [1, 2, 3]
append(items, counter)
for item in items
    print(f"Value: {item}")
