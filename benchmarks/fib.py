a, b = 0, 1
for _ in range(47):
    a, b = b, a + b
print(a)
