a = [1, 2]
b = a
append(a, 3)
a[0] = 4
r = ref a
@r[1] = 5
print(a, b)
d: dict = {"first": 10}
d["second"] = 20
d["first"] = 11
for key in d
    print(key, d[key])
print(len(d))
i = 0
while i < 10 {
    i = i + 1
    try {
        if i == 1 { continue }
        if i == 3 { break }
        for x in a
            if x == 5 { continue }
            print(i, x)
    } catch err { print(err) }
}
try { throw "done" } catch err { print(err) }
