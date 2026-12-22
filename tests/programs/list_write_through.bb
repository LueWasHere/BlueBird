# out: [2] [2]
a = [1]
b = ref a
@b[0] = 2
print(a, b)
