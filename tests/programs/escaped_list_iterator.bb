# out: 1
a = 0
r = ref a
for i in [1, 2, 3]
    if i == 1 { r = ref i }
print(r)
