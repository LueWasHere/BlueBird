# out: 0:1
# out: 1:1
# out: 2:1
for i in 0..3 {
    for j in 0..5
        if j == 0 { continue }
        if j == 2 { break }
        print(f"{i}:{j}")
}
