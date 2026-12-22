# out: [1, 2] [1, 2] [1, 2]
# out: [1, 2] [1, 2, 3, 4] [1, 2, 3, 4]
a = [1]
r = ref a
s = ref r
append(@s, 2)
print(a, r, s)
append(r, 3)
append(@s, 4)
print(a, r, s)
