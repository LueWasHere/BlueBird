# out: 2
# out: 3
# out: 5
fn inc(p: ref int32) { @p = p + 1 }
x: int32 = 1
inc(ref x)
print(x)
g = inc
g(ref x)
print(x)
class Box
    pub value = 4
fn bump(p: ref Box) { p.value = p.value + 1 }
b: Box = Box()
bump(ref b)
print(b.value)
