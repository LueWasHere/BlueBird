# out: first
saved = "before"
r = ref saved
for key in {"first": 1, "second": 2}
    if key == "first" { r = ref key; continue }
print(r)
