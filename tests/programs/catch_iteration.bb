# out: 0
# out: 1
# out: 2
for i in 0..3
    try { throw ValueError(f"{i}") }
    catch e { print(e.message) }
