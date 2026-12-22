# out: 5 1
fn step(n) {
    x = n
    r = ref x
    @r = x + 1
    return x
}
for i in 0..9000 { step(i) }
print(step(4), step(0))
