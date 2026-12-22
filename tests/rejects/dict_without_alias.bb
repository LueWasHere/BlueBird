# error: expected reference
a = {"k": 4}
@a["k"] = 7
print(a["k"])
