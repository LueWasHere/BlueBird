# error: immutable binding
a = 1
imut r = ref a
@r = 4
print(a)
