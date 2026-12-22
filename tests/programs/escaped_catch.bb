# out: 0
a = 0
r = ref a
for i in 0..3
    try { throw ValueError(f"{i}") }
    catch e
        if i == 0 { r = ref e }
print(r.message)
