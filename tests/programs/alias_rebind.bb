# out: 2 2 2
# out: 2 9 9
a = 1
b = ref a
c = ref b
@c = 2
print(a, b, c)
b = 9
print(a, b, c)
