# error: immutable binding
imut x = 1
a = ref x
b = ref a
@b = 3
print(x)
