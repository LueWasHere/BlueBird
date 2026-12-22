# out: 3 3
a = {"k": 1}
r = ref a
@r["k"] = 3
print(a["k"], r["k"])
