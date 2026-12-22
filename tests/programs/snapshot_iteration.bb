# out: [1, 2, 10, 20]
# out: [a, b] 3
xs = [1, 2]
for value in xs
    append(xs, value * 10)
print(xs)
d = {"a": 1, "b": 2}
keys = []
for key in d
    d["c"] = 3
    append(keys, key)
print(keys, len(d))
