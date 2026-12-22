N = 20000
s = ""
for i in 0..N
    s = s + "12"
total = 0
for i in 0..len(s)
    total = total + int64(s[i])
print(len(s), total)
