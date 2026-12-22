fn make(n)
    local: int32 = n
    return ref local

first = make(42)
i = 0
while i < 10000
    temporary = make(i)
    i = i + 1
print(first)
