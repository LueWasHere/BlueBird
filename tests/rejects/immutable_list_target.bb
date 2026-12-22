# error: immutable binding
imut a = [1]
r = ref a
@r[0] = 3
print(a)
