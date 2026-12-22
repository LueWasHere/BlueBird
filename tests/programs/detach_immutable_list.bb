# out: [1] [3]
imut a = [1]
r = ref a
r[0] = 3
print(a, r)
