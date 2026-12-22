# out: 1 3 3 3
a = 1
b = 2
r = ref a
s = ref r
r = ref b
@s = 3
print(a,b,r,s)
