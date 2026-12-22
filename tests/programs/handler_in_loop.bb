# out: 3
count = 0
for i in 0..6
    try {
        if i % 2 == 0 { throw OddError("skip") }
        continue
    } catch err: OddError {
        count = count + 1
    }
print(count)
